#include "Dialogs.h"
#include "Options.h"
#include "Ui.h"

namespace gtk {
using core::Kind;

/// The main screen, made again when the language changes.
struct Home {
  AdwNavigationPage *page = nullptr;
  int listener = 0;
};

Window::Window(AdwApplication *application, bool manager) : application_(application), manager_(manager) {
  window_ = ADW_APPLICATION_WINDOW(adw_application_window_new(GTK_APPLICATION(application)));
  gtk_window_set_title(GTK_WINDOW(window_), "RustDesk");
  gtk_window_set_default_size(GTK_WINDOW(window_), 400, 760);
  gtk_window_set_icon_name(GTK_WINDOW(window_), APP_ID);
  // A phone in landscape is 360 high, less its panel; the rest scrolls.
  gtk_widget_set_size_request(GTK_WIDGET(window_), 300, 240);
  toasts_ = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
  adw_application_window_set_content(window_, GTK_WIDGET(toasts_));
  navigation_ = ADW_NAVIGATION_VIEW(adw_navigation_view_new());
  adw_toast_overlay_set_child(toasts_, GTK_WIDGET(navigation_));
  g_signal_connect(navigation_, "popped", G_CALLBACK(+[](AdwNavigationView *, AdwNavigationPage *p, Window *w) { w->popped(p); }), this);

  app_ = std::make_unique<core::App>(*this, manager);
  home_ = std::make_unique<Home>();
  buildHome();
  app_->sharing.empty.connect([this] {
    // Nobody is left to look at: the process of the manager is over, and so is
    // a window that was closed while someone was connected.
    if (manager_ || !gtk_widget_get_visible(GTK_WIDGET(window_)))
      if (app_->idle()) g_application_quit(G_APPLICATION(application_));
  });
  g_signal_connect(window_, "close-request", G_CALLBACK(+[](GtkWindow *, Window *w) -> gboolean {
    w->closing();
    return TRUE;
  }), this);
}

Window::~Window() {
  app_->quit();
  dialogs_.clear();
}

void Window::popped(AdwNavigationPage *p) {
  // Not in the field of the id again: that would open the keyboard.
  core::post([this] {
    if (pages_.empty()) gtk_window_set_focus(GTK_WINDOW(window_), nullptr);
  });
  // Its widgets are still in sight while they leave, and they use the page:
  // both are kept until that is over.
  for (auto it = pages_.begin(); it != pages_.end(); ++it)
    if ((*it)->page == p) {
      gtk_widget_set_sensitive(GTK_WIDGET(p), FALSE);
      struct Leaving {
        std::unique_ptr<Page> page;
        GtkWidget *widget;
      };
      auto *gone = new Leaving{std::move(*it), GTK_WIDGET(g_object_ref(p))};
      pages_.erase(it);
      g_timeout_add(800, [](gpointer d) -> gboolean {
        std::unique_ptr<Leaving> gone(static_cast<Leaving *>(d));
        gone->page.reset();
        g_object_unref(gone->widget);
        return G_SOURCE_REMOVE;
      }, gone);
      break;
    }
}

void Window::closing() {
  for (const auto &s : std::vector(app_->sessions)) s->close();
  if (app_->sharing.busy() && !manager_) {
    // As on Android, closing the app does not cut off who is connected.
    gtk_widget_set_visible(GTK_WIDGET(window_), FALSE);
    return;
  }
  app_->quit();
  // Time for the core to say goodbye to the other side.
  gtk_widget_set_visible(GTK_WIDGET(window_), FALSE);
  g_timeout_add(250, [](gpointer a) -> gboolean { return g_application_quit(G_APPLICATION(a)), G_SOURCE_REMOVE; }, application_);
}

void Window::present() { gtk_window_present(GTK_WINDOW(window_)); }

void Window::buildHome() {
  auto &sharing = app_->sharing;
  if (home_->listener) sharing.changed.disconnect(home_->listener);
  const std::string tab = stack_ ? adw_view_stack_get_visible_child_name(stack_) : manager_ ? "share" : "connection";

  GtkWidget *bars = adw_toolbar_view_new();
  GtkWidget *header = adw_header_bar_new();
  adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("RustDesk", ""));
  // Phosh has its own way to close, and there is no room to spare.
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), header);
  GtkWidget *share_menu = menuButton("more", tr("Settings"), [&sharing] { return sharing.menu(); });
  adw_header_bar_pack_end(ADW_HEADER_BAR(header), share_menu);
  GtkWidget *scan = iconButton("qr", tr("Scan QR code"), [this] { openScanner(); });
  adw_header_bar_pack_end(ADW_HEADER_BAR(header), scan);

  stack_ = ADW_VIEW_STACK(adw_view_stack_new());
  const bool connects = core::call("is_incoming_only") != true && !manager_, shares = core::call("is_outgoing_only") != true;
  auto page = [&](GtkWidget *w, const char *name, const std::string &title, const char *pic) {
    return adw_view_stack_add_titled_with_icon(stack_, w, name, title.c_str(), iconName(pic).c_str());
  };
  if (connects) page(connectionPage(*this), "connection", tr("Connection"), "connection");
  AdwViewStackPage *chat = nullptr, *share = nullptr;
  if (shares) {
    chat = page(chatPage(*this), "chat", tr("Chat"), "chat");
    share = page(sharePage(*this), "share", tr("Share screen"), "share");
  }
  if (!manager_) page(settingsPage(*this, ""), "settings", tr("Settings"), "settings");

  auto follow = [this, share_menu, scan, scans = core::Settings::hasServer(), &sharing] {
    const char *now = adw_view_stack_get_visible_child_name(stack_);
    const bool here = g_strcmp0(now, "share") == 0;
    gtk_widget_set_visible(share_menu, here && !manager_);
    gtk_widget_set_visible(scan, scans && g_strcmp0(now, "settings") == 0);
    sharing.setVisible(here);
    app_->peers.setVisible(g_strcmp0(now, "connection") == 0);
  };
  on(stack_, "notify::visible-child", follow);
  // On the page of the unread messages and of who asks to come in.
  auto badges = [&sharing, chat, share] {
    int unread = 0, waiting = 0;
    for (const auto &c : sharing.clients) unread += c.chat->unread, waiting += !c.accepted && !c.gone;
    if (chat) adw_view_stack_page_set_badge_number(chat, unread), adw_view_stack_page_set_needs_attention(chat, unread > 0);
    if (share) adw_view_stack_page_set_badge_number(share, waiting), adw_view_stack_page_set_needs_attention(share, waiting > 0);
  };
  home_->listener = sharing.changed.connect(badges);

  GtkWidget *switcher = adw_view_switcher_bar_new();
  adw_view_switcher_bar_set_stack(ADW_VIEW_SWITCHER_BAR(switcher), stack_);
  adw_view_switcher_bar_set_reveal(ADW_VIEW_SWITCHER_BAR(switcher), TRUE);
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), GTK_WIDGET(stack_));
  adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(bars), switcher);
  adw_view_stack_set_visible_child_name(stack_, tab.c_str());

  AdwNavigationPage *made = adw_navigation_page_new(bars, "RustDesk");
  AdwNavigationPage *pages[] = {made};
  adw_navigation_view_replace(navigation_, pages, 1);
  home_->page = made;
  follow(), badges();
}

void Window::languageChanged() {
  // The rows being tapped belong to what is about to go.
  core::post([this] { buildHome(); });
}

void Window::show(const std::string &tab) { adw_view_stack_set_visible_child_name(stack_, tab.c_str()); }

void Window::push(std::unique_ptr<Page> page) {
  AdwNavigationPage *p = page->page;
  pages_.push_back(std::move(page));
  adw_navigation_view_push(navigation_, p);
}

void Window::pop() { adw_navigation_view_pop(navigation_); }

void Window::fullscreen(bool on) {
  if (on) {
    gtk_window_fullscreen(GTK_WINDOW(window_));
  } else {
    gtk_window_unfullscreen(GTK_WINDOW(window_));
  }
}

void Window::toast(const std::string &text) {
  AdwToast *t = adw_toast_new("");
  adw_toast_set_use_markup(t, FALSE);
  adw_toast_set_title(t, text.c_str());
  adw_toast_set_timeout(t, 3);
  // The newest one is what matters: no queue.
  static AdwToast *last = nullptr;
  if (last) adw_toast_dismiss(last);
  g_set_weak_pointer(&last, t);
  adw_toast_overlay_add_toast(toasts_, t);
}

void Window::copy(const std::string &text) { gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(window_)), text.c_str()); }

void Window::paste(std::function<void(const std::string &)> done) {
  gdk_clipboard_read_text_async(gtk_widget_get_clipboard(GTK_WIDGET(window_)), nullptr, [](GObject *o, GAsyncResult *r, gpointer d) {
    std::unique_ptr<std::function<void(const std::string &)>> done(static_cast<std::function<void(const std::string &)> *>(d));
    char *t = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(o), r, nullptr);
    (*done)(t ? t : "");
    g_free(t);
  }, new std::function<void(const std::string &)>(std::move(done)));
}

void Window::openLink(const std::string &address) {
  GtkUriLauncher *l = gtk_uri_launcher_new(address.c_str());
  gtk_uri_launcher_launch(l, GTK_WINDOW(window_), nullptr, nullptr, nullptr);
  g_object_unref(l);
}

void Window::openSession(std::shared_ptr<core::Session> session) {
  switch (session->target().kind) {
    case Kind::Files:
      return push(filesPage(*this, session));
    case Kind::Terminal:
      return push(terminalPage(*this, session));
    default:
      push(remotePage(*this, session));
  }
}

void Window::openSettings(const std::string &name) {
  struct SettingsPage : Page {};
  auto p = std::make_unique<SettingsPage>();
  GtkWidget *bars = adw_toolbar_view_new();
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), adw_header_bar_new());
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), settingsPage(*this, name));
  p->page = adw_navigation_page_new(bars, core::Settings::title(name).c_str());
  push(std::move(p));
}

void Window::openScanner() { push(scanPage(*this)); }

void Window::pickFiles(bool folders, std::function<void(const std::vector<std::string> &)> done) {
  using Done = std::function<void(const std::vector<std::string> &)>;
  GtkFileDialog *d = gtk_file_dialog_new();
  auto finish = [](GListModel *files, gpointer data) {
    std::unique_ptr<Done> done(static_cast<Done *>(data));
    std::vector<std::string> paths;
    for (guint i = 0; files && i < g_list_model_get_n_items(files); ++i) {
      auto *f = G_FILE(g_list_model_get_item(files, i));
      if (char *p = g_file_get_path(f)) paths.push_back(p), g_free(p);
      g_object_unref(f);
    }
    g_clear_object(&files);
    if (!paths.empty()) (*done)(paths);
  };
  static auto end = finish;
  auto *kept = new Done(std::move(done));
  if (folders) {
    gtk_file_dialog_select_multiple_folders(d, GTK_WINDOW(window_), nullptr, [](GObject *o, GAsyncResult *r, gpointer data) {
      end(gtk_file_dialog_select_multiple_folders_finish(GTK_FILE_DIALOG(o), r, nullptr), data);
    }, kept);
  } else {
    gtk_file_dialog_open_multiple(d, GTK_WINDOW(window_), nullptr, [](GObject *o, GAsyncResult *r, gpointer data) {
      end(gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(o), r, nullptr), data);
    }, kept);
  }
  g_object_unref(d);
}

void Window::applyTheme(const std::string &theme) {
  adw_style_manager_set_color_scheme(adw_style_manager_get_default(), theme == "dark" ? ADW_COLOR_SCHEME_FORCE_DARK
                                                                      : theme == "light" ? ADW_COLOR_SCHEME_FORCE_LIGHT
                                                                                         : ADW_COLOR_SCHEME_DEFAULT);
}

void Window::bringForward() {
  // The windows are not there yet while the core starts.
  if (!stack_) return;
  gtk_window_present(GTK_WINDOW(window_));
}

void Window::keepAwake(bool on) {
  auto *a = GTK_APPLICATION(application_);
  if (on && !awake_) {
    awake_ = gtk_application_inhibit(a, GTK_WINDOW(window_), GtkApplicationInhibitFlags(GTK_APPLICATION_INHIBIT_IDLE | GTK_APPLICATION_INHIBIT_SUSPEND), "RustDesk");
  } else if (!on && awake_) {
    gtk_application_uninhibit(a, awake_);
    awake_ = 0;
  }
}
}  // namespace gtk
