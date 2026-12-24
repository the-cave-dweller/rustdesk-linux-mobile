// What a keyboard writes on an item that is not a text field, be it the one of
// the phone or a real one.
#pragma once
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <functional>
#include <string>

struct Typing {
  std::function<void(const std::string &)> text;
  std::function<bool(const std::string &x11)> named;
  bool shown = false;  // the keyboard of the phone was asked for

  void input(QInputMethodEvent *e);
  /// The name of X11 of a key that writes nothing.
  static std::string name(int key);
  /// A key by its meaning. False when it is not used.
  bool key(QKeyEvent *e);
  static QVariant query(Qt::InputMethodQuery q, bool shown, const QRectF &where);
};
