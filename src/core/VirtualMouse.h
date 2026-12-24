// The mouse that the Android app draws over the remote screen for who wants
// buttons under the finger. In touch mode it is a whole mouse that is dragged
// around, with the pointer at its tip; in mouse mode, a wheel, two buttons and
// a joystick. Here is all of it but the brush: what a finger does to it, and
// what there is to draw.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "Canvas.h"
#include "Timer.h"

namespace core {
/// An outline to fill and to trace. Colours are 0xaarrggbb; 0 does without.
struct Figure {
  struct Step {
    enum Kind { Move, Line, Curve, Close } kind;
    Point a, b, c;  // Curve: two handles and the end
  };
  std::vector<Step> steps;
  uint32_t fill = 0, line = 0;
  double width = 1;

  static Figure circle(Point centre, double radius);
  /// The radii of the corners, from the top left one clockwise.
  static Figure box(Rect r, double tl, double tr, double br, double bl);
  static Figure path(std::vector<Point> points);
  Figure &filled(uint32_t colour) { return fill = colour, *this; }
  Figure &traced(uint32_t colour, double w) { return line = colour, width = w, *this; }
  /// A circle quarter or an ellipse half, added to the outline.
  void arc(Point centre, double rx, double ry, double from, double to, bool first = false);
  void close() { steps.push_back({Step::Close, {}, {}, {}}); }
};

struct Drawing {
  std::vector<Figure> figures;
  bool pointer = false;  // the pointer of the other side goes with its tip here
  Point tip;
  double scale = 1;
};

class VirtualMouse {
 public:
  struct Target {
    virtual ~Target() = default;
    /// The other side is one that has a use for it, and may be controlled.
    virtual bool wanted() = 0;
    virtual bool touching() = 0;  // in touch mode
    virtual void press(const char *button, bool down) = 0;
    virtual void wheel(int steps) = 0;
    virtual void push(double dx, double dy) = 0;
    /// The same told as steps and not as a place, for games and the like.
    virtual void pushRelative(int dx, int dy) = 0;
    virtual Canvas &canvasOf() = 0;
  };
  explicit VirtualMouse(Target &target) : target_(target) {}
  std::function<void()> changed;

  // What the person chose, for every session.
  static bool on();
  static bool stick();
  static double size();
  void setOn(bool on);
  void setStick(bool on);
  void setSize(double size);
  bool relative = false;  // of the joystick; only while this session lasts
  static constexpr double kLeast = 0.8, kMost = 1.8;

  void setView(double width, double height);
  bool visible() const;
  Drawing drawing() const;

  /// A finger. False when it is not for the mouse.
  bool begin(long id, Point p);
  bool update(long id, Point p);
  bool end(long id);
  void cancel();

 private:
  enum Part { None, Body, Left, Right, Middle, Ring, Shut, Small, WheelUp, WheelDown, WheelMiddle, ButtonLeft, ButtonRight, Stick };
  struct Finger {
    Part part = None;
    Point start, now;
    bool moved = false;
    bool held = false;  // ButtonLeft and ButtonRight: the button is down there
  };
  Part partAt(Point p) const;
  bool pressed(Part part) const;
  void settle();
  void notify();
  double scale() const { return small_ ? size() * 0.3 : size(); }
  Point origin() const;  // of the body
  void move(double dx, double dy);
  void roll();
  void lean(double times);
  void stopRolling();
  void shrink(bool small);
  void awake();
  void release(Finger &f);
  Rect wheelRect() const;
  Rect buttonRect(bool left) const;
  Point stickCentre() const;
  std::string placeKey(bool left) const;
  void loadButtons();

  Target &target_;
  double width_ = 0, height_ = 0;
  std::map<long, Finger> fingers_;
  // Touch mode.
  Point place_;
  bool small_ = false;
  double roll_x_ = 0, roll_y_ = 0, speed_ = 1;
  int angle_ = 0;  // of the ring, in steps of six degrees
  Point ring_;
  Timer shrink_, rolling_;
  // Mouse mode.
  Point left_, right_;
  Point stick_, rest_;  // from its centre; what is less than a step
  Timer hold_left_, hold_right_, repeat_, stick_timer_;
};
}  // namespace core
