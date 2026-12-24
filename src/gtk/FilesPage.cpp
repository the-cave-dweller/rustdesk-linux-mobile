// Transfer of files: one side at a time, as on the phone's app.
#include "FilesPage.h"

#include "Ui.h"

namespace gtk {
namespace {
using core::FileEntry;
using core::Files;

class FilesPage : public Page, public core::SessionView {
 public:
  FilesPage(Window &w, std::shared_ptr<core::Session> session);
  ~FilesPage() override;
  void frame(const uint8_t *, int, int) override {}
  void canvasChanged() override {}
  void pointerChanged() override {}
  void changed() override {}
  void closed() override;

 private:
  void refresh();
  void crumbs();
  void sheet();
  void bind(GtkListItem *item);

  Window &window_;
  std::shared_ptr<core::Session> session_;
  std::unique_ptr<core::FilesPage> files_;
  GtkWidget *b_local_, *b_remote_, *crumbs_, *list_, *status_, *stack_, *sheet_, *spinner_;
  GtkStringList *names_;
  int listener_ = 0;
  bool over_done_ = false;
  // What the list shows now, so that progress of a job does not make it again.
  std::string place_, crumbs_shown_, sheet_shown_ = "?";
  std::vector<std::string> shown_;
};

FilesPage::FilesPage(Window &w, std::shared_ptr<core::Session> session) : window_(w), session_(std::move(session)) {
  session_->setView(this);
  // The files of a session are made when it starts.
  session_->start();
  files_ = std::make_unique<core::FilesPage>(session_->files);
  core::FilesPage &files = *files_;

  GtkWidget *bars = adw_toolbar_view_new(), *header = adw_header_bar_new();
  adw_header_bar_set_show_back_button(ADW_HEADER_BAR(header), FALSE);
  // The cross of the page is enough, and there is no room for two.
  adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
  adw_header_bar_pack_start(ADW_HEADER_BAR(header), iconButton("close", tr("Disconnect"), [this] { session_->askClose(); }));
  GtkWidget *sides = box(GTK_ORIENTATION_HORIZONTAL);
  css(sides, "linked");
  auto side = [&](const char *pic, const std::string &text) {
    GtkWidget *b = gtk_toggle_button_new(), *in = box(GTK_ORIENTATION_HORIZONTAL, 6);
    add(in, icon(pic, 18)), add(in, gtk_label_new(text.c_str()));
    gtk_button_set_child(GTK_BUTTON(b), in);
    css(b, "rd-mode");
    add(sides, b);
    return b;
  };
  b_local_ = side("phone", tr("Local")), b_remote_ = side("screen", tr("Remote"));
  gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b_remote_), GTK_TOGGLE_BUTTON(b_local_));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b_local_), TRUE);
  on(b_local_, "toggled", [this, &files] { files.show(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b_local_))); });
  adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), sides);
  adw_header_bar_pack_end(ADW_HEADER_BAR(header), menuButton("more", tr("More"), [&files] { return files.menu(); }));
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), header);

  GtkWidget *body = box(GTK_ORIENTATION_VERTICAL);
  GtkWidget *path = box(GTK_ORIENTATION_HORIZONTAL, 0);
  css(path, "rd-path");
  add(path, iconButton("back", tr("Back"), [&files] { files.back(); }));
  add(path, iconButton("home", tr("Home"), [&files] { files.home(); }));
  add(path, iconButton("parent", tr("Parent directory"), [&files] { files.up(); }));
  GtkWidget *along = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(along), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
  gtk_widget_set_hexpand(along, TRUE);
  crumbs_ = box(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(along), crumbs_);
  // The end of a long path is what matters.
  g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(along)), "changed",
                   G_CALLBACK(+[](GtkAdjustment *a, gpointer) { gtk_adjustment_set_value(a, gtk_adjustment_get_upper(a)); }), nullptr);
  add(path, along);
  spinner_ = gtk_spinner_new();
  add(path, spinner_);
  add(path, menuButton("sort", tr("Sort by"), [&files] { return files.sortMenu(); }));
  add(body, path);

  names_ = gtk_string_list_new(nullptr);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
  g_signal_connect(factory, "setup", G_CALLBACK(+[](GtkSignalListItemFactory *, GtkListItem *i, gpointer) {
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 12);
    css(row, "rd-file");
    gtk_list_item_set_child(i, row);
  }), nullptr);
  g_signal_connect(factory, "bind", G_CALLBACK(+[](GtkSignalListItemFactory *, GtkListItem *i, FilesPage *p) { p->bind(i); }), this);
  GtkNoSelection *model = gtk_no_selection_new(G_LIST_MODEL(g_object_ref(names_)));
  list_ = gtk_list_view_new(GTK_SELECTION_MODEL(model), factory);
  gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(list_), TRUE);
  css(list_, "rd-files");
  // Later: the list may be filled again.
  g_signal_connect(list_, "activate", G_CALLBACK(+[](GtkListView *, guint n, FilesPage *p) {
    core::post([p, n, s = p->session_] {
      if (!p->over_done_) p->files_->tapped(n);
    });
  }), this);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list_);
  stack_ = gtk_stack_new();
  gtk_widget_set_vexpand(stack_, TRUE);
  gtk_stack_add_named(GTK_STACK(stack_), scroll, "list");
  status_ = label("", "dim-label", true);
  gtk_label_set_xalign(GTK_LABEL(status_), 0.5), gtk_label_set_justify(GTK_LABEL(status_), GTK_JUSTIFY_CENTER);
  gtk_stack_add_named(GTK_STACK(stack_), status_, "status");
  add(body, stack_);
  sheet_ = box(GTK_ORIENTATION_VERTICAL);
  css(sheet_, "rd-sheet");
  add(body, sheet_);
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), body);

  page = adw_navigation_page_new(bars, tr("Transfer file").c_str());
  adw_navigation_page_set_can_pop(page, FALSE);
  listener_ = files.changed.connect([this] { refresh(); });
  refresh();
}

FilesPage::~FilesPage() {
  session_->setView(nullptr);
  files_->changed.disconnect(listener_);
  g_object_unref(names_);
}

void FilesPage::closed() {
  if (over_done_) return;
  over_done_ = true;
  window_.pop();
}

void FilesPage::refresh() {
  if (over_done_) return;
  const Files::Side &s = files_->here();
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(files_->local() ? b_local_ : b_remote_), TRUE);
  // Made again only when the names, or what is said of them, changed.
  std::vector<std::string> now{files_->choosing() ? "s" : ""};
  for (const FileEntry &e : s.entries)
    now.push_back(e.path + "\n" + std::to_string(e.size) + "\n" + std::to_string(e.modified) + (files_->selected(e) ? "+" : ""));
  const std::string place = (files_->local() ? "L" : "R") + s.path;
  if (now != shown_ || place != place_) {
    GtkAdjustment *a = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(list_));
    const double at = place == place_ && a ? gtk_adjustment_get_value(a) : 0;
    shown_ = std::move(now), place_ = place;
    std::vector<const char *> names;
    for (const FileEntry &e : s.entries) names.push_back(e.name.c_str());
    names.push_back(nullptr);
    gtk_string_list_splice(names_, 0, g_list_model_get_n_items(G_LIST_MODEL(names_)), names.data());
    if (a) gtk_adjustment_set_value(a, at);
  }
  gtk_spinner_set_spinning(GTK_SPINNER(spinner_), s.loading);
  gtk_widget_set_visible(spinner_, s.loading);
  const std::string status = files_->status();
  gtk_label_set_text(GTK_LABEL(status_), status.c_str());
  gtk_stack_set_visible_child_name(GTK_STACK(stack_), s.entries.empty() || !s.error.empty() ? "status" : "list");
  crumbs();
  sheet();
}

void FilesPage::crumbs() {
  const auto parts = files_->files().crumbs(files_->local());
  std::string key = files_->local() ? "L" : "R";
  for (auto &p : parts) key += "\n" + p.second;
  if (key == crumbs_shown_) return;
  crumbs_shown_ = key;
  removeAll(crumbs_);
  for (auto &[name, path] : parts) {
    if (gtk_widget_get_first_child(crumbs_)) {
      GtkWidget *i = icon("arrow", 16);
      css(i, "dim-label");
      add(crumbs_, i);
    }
    GtkWidget *b = gtk_button_new_with_label(name.c_str());
    css(b, "flat"), css(b, "rd-crumb");
    on(b, "clicked", [this, path = path] {
      core::post([f = session_->files, l = files_->local(), path] { f->open(l, path); });
    });
    add(crumbs_, b);
  }
}

void FilesPage::bind(GtkListItem *item) {
  GtkWidget *row = gtk_list_item_get_child(item);
  removeAll(row);
  const guint n = gtk_list_item_get_position(item);
  const Files::Side &s = files_->here();
  if (n >= s.entries.size()) return;
  const FileEntry &e = s.entries[n];
  GtkWidget *pic = icon(e.drive ? "drive" : e.folder ? "folder_filled" : "file", 30);
  css(pic, e.folder || e.drive ? "accent" : "dim-label");
  add(row, pic);
  GtkWidget *lines = box(GTK_ORIENTATION_VERTICAL, 2);
  gtk_widget_set_hexpand(lines, TRUE), gtk_widget_set_valign(lines, GTK_ALIGN_CENTER);
  GtkWidget *name = label(e.name);
  gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_MIDDLE);
  add(lines, name);
  if (!e.drive) add(lines, label(e.about(), "rd-detail"));
  add(row, lines);
  if (files_->selecting()) {
    GtkWidget *c = gtk_check_button_new();
    css(c, "selection-mode");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(c), files_->selected(e));
    on(c, "toggled", [this, c, n] {
      core::post([this, n, s = session_, now = bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(c)))] {
        if (!over_done_) files_->select(n, now);
      });
    });
    add(row, c);
  } else if (!files_->choosing() && !e.drive) {
    add(row, menuButton("more", tr("More"), [this, n] { return files_->entryMenu(n); }));
  }
}

/// What is being done: things chosen to be sent, or the job under way.
void FilesPage::sheet() {
  const core::FilesPage::Sheet s = files_->sheet();
  const std::string key = s.title + "|" + s.text + "|" + s.icon + "|" + std::to_string(s.part) + (files_->local() ? "L" : "R");
  if (key == sheet_shown_) return;
  sheet_shown_ = key;
  removeAll(sheet_);
  gtk_widget_set_visible(sheet_, !s.title.empty());
  if (s.title.empty()) return;
  GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 12);
  if (s.waiting) {
    GtkWidget *w = gtk_spinner_new();
    gtk_spinner_start(GTK_SPINNER(w));
    gtk_widget_set_size_request(w, 26, 26);
    add(row, w);
  } else {
    GtkWidget *i = icon(s.icon, 26);
    css(i, s.failed ? "error" : "accent");
    add(row, i);
  }
  GtkWidget *lines = box(GTK_ORIENTATION_VERTICAL, 2);
  gtk_widget_set_hexpand(lines, TRUE), gtk_widget_set_valign(lines, GTK_ALIGN_CENTER);
  add(lines, label(s.title, "heading"));
  GtkWidget *l = label(s.text, "rd-detail");
  gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_MIDDLE), gtk_label_set_lines(GTK_LABEL(l), 3);
  add(lines, l);
  add(row, lines);
  for (const auto &a : s.actions) {
    GtkWidget *b = iconButton(a.icon, a.label, [run = a.run] { core::post(run); });
    gtk_widget_set_sensitive(b, a.enabled);
    add(row, b);
  }
  add(sheet_, row);
  if (s.part >= 0) {
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), s.part);
    add(sheet_, bar);
  }
}
}  // namespace

std::unique_ptr<Page> filesPage(Window &w, std::shared_ptr<core::Session> session) {
  return std::make_unique<FilesPage>(w, std::move(session));
}
}  // namespace gtk
