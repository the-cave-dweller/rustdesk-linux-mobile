// Where the remote screen is on ours: its scale, its place and the pointer.
// The behaviour of CanvasModel and CursorModel of the Android app. Nothing here
// draws or talks to the core, so the tests run it alone.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

namespace core {
struct Point {
  double x = 0, y = 0;
};
struct Rect {
  double x = 0, y = 0, w = 0, h = 0;
  double right() const { return x + w; }
  double bottom() const { return y + h; }
  bool holds(Point p) const { return p.x >= x && p.x <= right() && p.y >= y && p.y <= bottom(); }
};

class Canvas {
 public:
  /// Tells the remote where its pointer goes, in its own coordinates.
  std::function<void(double x, double y)> send_move;
  std::function<void()> changed;

  /// The space for the remote screen, in logical pixels, and how many real
  /// pixels one has. `top` is what the bar of keys covers.
  void setView(double width, double height, double density, double top = 0);
  /// The display being shown, in the coordinates of the remote desktop.
  void setDisplay(Rect display);
  /// original, adaptive or custom (with its scale).
  void setStyle(const std::string &style, double custom_scale = 1);
  /// Back to the style, with the pointer in sight.
  void reset();

  // The picture.
  double scale() const { return scale_; }
  /// The picture on our screen.
  Rect picture() const { return {x_, y_ + top_, display_.w * scale_, display_.h * scale_}; }
  void pan(double dx, double dy);
  void zoom(double factor, Point focus);
  bool locked = false;
  Rect display() const { return display_; }
  Rect visible() const;

  // The pointer, in the coordinates of the remote desktop.
  Point pointer() const { return pointer_; }
  Point pointerOnScreen() const;
  Point toRemote(Point screen) const;
  bool inPicture(Point screen) const;
  /// The remote moved its pointer.
  void remoteMoved(double x, double y);
  /// Touch mode: the pointer goes under the finger. False outside the picture.
  bool moveTo(Point screen);
  /// The same without leaving the display, and without moving the picture.
  void pointAt(Point screen);
  /// Moves it as a real mouse would, even past the edge.
  void hover(Point screen);
  /// Mouse mode: the finger pushes the pointer as on a touchpad, and the picture
  /// follows when it is larger than the screen.
  void push(double dx, double dy);
  /// Touch mode: the pointer is dragged along.
  void drag(double dx, double dy);

  /// Remembers and restores the view around the use of the keyboard.
  void keep() { kept_ = true, kept_x_ = x_, kept_y_ = y_, kept_scale_ = scale_; }
  void restore();
  bool touched = false;  // moved or zoomed by hand since the style was applied

 private:
  void applyStyle();
  void centre();
  void notify() const {
    if (changed) changed();
  }
  void movePointer(double x, double y);

  double width_ = 0, height_ = 0, density_ = 1, top_ = 0;
  Rect display_;
  std::string style_ = "adaptive";
  double custom_ = 1;
  double x_ = 0, y_ = 0, scale_ = 1;
  Point pointer_;
  bool kept_ = false;
  double kept_x_ = 0, kept_y_ = 0, kept_scale_ = 1;
};
}  // namespace core
