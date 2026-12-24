#pragma once
#include "Ui.h"

namespace gtk {
/// A dialog of the core on the screen: a sheet from below on a phone.
struct Window::OpenDialog {
  OpenDialog(Window &w, const core::Dialog &d);
  ~OpenDialog();
  void show(const core::Dialog &d);
  void press(const std::string &button);
  void busy(bool on, const std::string &error);
  void more(const std::vector<core::Item> &items);
  void close();

  Window &window;
  core::Dialog what;
  AdwDialog *dialog = nullptr;
  int serial = 0;  // grows each time it shows something else

 private:
  struct Shown {
    core::Item item;
    GtkWidget *whole;  // what is hidden when it does not apply
  };
  /// The widgets stay for a moment while the dialog leaves; this may not.
  template <class F> void follow(gpointer object, const char *signal, F f) { on(object, signal, alive_.guard(std::move(f))); }
  void build();
  void addItem(GtkWidget *content, GtkWidget *&list, const core::Item &i);
  void set(const std::string &key, const std::string &value, bool tell = true);
  void refresh();
  void count();
  void fit();
  core::json values_;
  std::vector<Shown> items_;
  std::map<std::string, GtkWidget *> buttons_;
  GtkWidget *error_ = nullptr, *spinner_ = nullptr, *buttons_box_ = nullptr, *first_ = nullptr;
  GtkWidget *content_ = nullptr, *list_ = nullptr;
  GtkEventController *listens_ = nullptr;  // to the keys of all of it
  int left_ = 0;
  core::Alive alive_;
  core::Timer timer_;
  std::map<std::string, std::unique_ptr<core::Timer>> later_;
};
}  // namespace gtk
