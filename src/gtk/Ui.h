// The interface in GTK 4 and libadwaita.
#pragma once
#include <adwaita.h>

#include <functional>
#include <map>
#include <memory>
#include <string>

#include "App.h"

namespace gtk {
using core::tr;

// Small helpers ---------------------------------------------------------------

/// Runs a function on a signal; the arguments of the signal are left out. The
/// function goes away with the object.
template <class F> gulong on(gpointer object, const char *signal, F f) {
  auto *kept = new F(std::move(f));
  return g_signal_connect_data(object, signal, G_CALLBACK(+[](F *f) { (*f)(); }), kept,
                               [](gpointer p, GClosure *) { delete static_cast<F *>(p); }, G_CONNECT_SWAPPED);
}
/// Runs a function when a widget is destroyed.
template <class F> void atEnd(gpointer object, F f) { on(object, "destroy", std::move(f)); }

GtkWidget *icon(const std::string &name, int size = 0);
std::string iconName(const std::string &name);
/// An icon by its name, or a drawing that the server sent as SVG.
GtkWidget *drawing(const std::string &icon, int size);
GtkWidget *iconButton(const std::string &name, const std::string &label, std::function<void()> run);
GtkWidget *label(const std::string &text, const char *css = nullptr, bool wrap = false);
GtkWidget *box(GtkOrientation orientation, int spacing = 0);
void add(GtkWidget *box, GtkWidget *child);
void removeAll(GtkWidget *box);
void css(GtkWidget *w, const char *name, bool on = true);
/// A menu that opens from a widget, made each time.
void popMenu(GtkWidget *from, const core::Menu &menu, GtkPositionType side = GTK_POS_BOTTOM);
GtkWidget *menuButton(const std::string &icon, const std::string &label, std::function<core::Menu()> menu,
                      GtkPositionType side = GTK_POS_BOTTOM);
GdkTexture *qrCode(const std::string &text);
/// A tag of an address book. `chosen` is told what the person turns on and off,
/// and `menu` is called when it is held or pressed with the other button.
GtkWidget *chip(const std::string &text, const std::string &colour, bool on, std::function<void(bool)> chosen, std::function<void(GtkWidget *)> menu = {});
/// The name of a class that paints the background with a colour, "#rrggbb".
std::string colourClass(const std::string &colour);
/// A box that starts another line when there is no more room.
GtkWidget *wrapBox(int spacing);
/// A key of a bar over the remote screen; it never takes the focus.
GtkWidget *keyButton(const std::string &text, const char *icon, std::function<void()> run);

// The program ------------------------------------------------------------------

/// A page of the navigation, with what it has to undo when it goes away.
struct Page {
  virtual ~Page() = default;
  AdwNavigationPage *page = nullptr;
};

class Window : public core::Ui {
 public:
  Window(AdwApplication *application, bool manager);
  ~Window() override;
  void present();
  core::App &app() { return *app_; }
  GtkWidget *window() { return GTK_WIDGET(window_); }

  void showDialog(const core::Dialog &d) override;
  void closeDialog(const std::string &tag) override;
  void dialogBusy(const std::string &tag, bool busy, const std::string &error) override;
  void addItems(const std::string &tag, const std::vector<core::Item> &items) override;
  void toast(const std::string &text) override;
  void copy(const std::string &text) override;
  void paste(std::function<void(const std::string &)> done) override;
  void openLink(const std::string &address) override;
  void openSession(std::shared_ptr<core::Session> session) override;
  void openSettings(const std::string &page) override;
  void openScanner() override;
  void pickFiles(bool folders, std::function<void(const std::vector<std::string> &)> done) override;
  void applyTheme(const std::string &theme) override;
  void languageChanged() override;
  void bringForward() override;
  void keepAwake(bool on) override;

  void push(std::unique_ptr<Page> page);
  void pop();
  void fullscreen(bool on);
  /// The tab of the main screen: connection, chat, share, settings.
  void show(const std::string &tab);
  void openChat(int client);

 private:
  void buildHome();
  void closing();
  void popped(AdwNavigationPage *page);

  AdwApplication *application_;
  AdwApplicationWindow *window_ = nullptr;
  AdwToastOverlay *toasts_ = nullptr;
  AdwNavigationView *navigation_ = nullptr;
  AdwViewStack *stack_ = nullptr;
  GtkCssProvider *style_ = nullptr;
  std::unique_ptr<core::App> app_;
  std::vector<std::unique_ptr<Page>> pages_;
  struct OpenDialog;
  std::map<std::string, std::unique_ptr<OpenDialog>> dialogs_;
  std::vector<std::unique_ptr<OpenDialog>> leaving_;
  unsigned awake_ = 0;
  bool manager_;
  friend struct Home;
  std::unique_ptr<struct Home> home_;
};

// The screens. The ones of the main screen are widgets; the others are pages.
GtkWidget *connectionPage(Window &w);
GtkWidget *sharePage(Window &w);
GtkWidget *settingsPage(Window &w, const std::string &name);
GtkWidget *chatPage(Window &w);
/// A conversation; `say` sends what is written, `seen` is told when the unread
/// messages were shown.
GtkWidget *chatView(core::Chat &chat, std::function<void(const std::string &)> say, std::function<void()> seen = {});
std::unique_ptr<Page> scanPage(Window &w);
std::unique_ptr<Page> remotePage(Window &w, std::shared_ptr<core::Session> session);
std::unique_ptr<Page> filesPage(Window &w, std::shared_ptr<core::Session> session);
std::unique_ptr<Page> terminalPage(Window &w, std::shared_ptr<core::Session> session);
}  // namespace gtk
