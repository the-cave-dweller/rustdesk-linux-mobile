// The keyboard of the phone and a real one, for a widget that is not a text
// field: the remote screen and the terminal.
#pragma once
#include "Ui.h"

namespace gtk {
class Keyboard {
 public:
  struct Actions {
    std::function<void(const std::string &)> text;     // written with the keyboard of the phone
    std::function<void(const std::string &)> named;    // its Enter, arrows…: names of GDK
    /// A key of a real keyboard; true when it was used.
    std::function<bool(guint keyval, guint code, GdkModifierType state, bool down)> real;
  };
  Keyboard(GtkWidget *widget, GtkInputPurpose purpose, Actions actions);
  ~Keyboard();
  /// Asks the system for the keyboard of the phone, or to put it away.
  void show(bool on);
  bool shown() const { return shown_; }

 private:
  bool key(GdkEvent *event, guint keyval, guint code, GdkModifierType state, bool down);
  GtkWidget *widget_;
  GtkIMContext *context_;
  Actions actions_;
  bool shown_ = false;
};
}  // namespace gtk
