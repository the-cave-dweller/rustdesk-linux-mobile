// Turns touches into what the person means, the way the Android app explains
// it in its help: touch mode, where the finger is the pointer, and mouse mode,
// where the screen is a touchpad. Shared by both interfaces and by the tests.
#pragma once
#include <functional>
#include <map>

#include "Canvas.h"
#include "Timer.h"

namespace core {
class Gestures {
 public:
  enum Button { Left, Right };
  struct Target {
    virtual ~Target() = default;
    /// The pointer under the finger; false when it is outside the picture.
    virtual bool moveTo(Point p) = 0;
    virtual void press(Button button, bool down) = 0;
    /// The pointer pushed as on a touchpad, and dragged under the finger.
    virtual void push(double dx, double dy) = 0;
    virtual void drag(double dx, double dy) = 0;
    /// The picture.
    virtual void pan(double dx, double dy) = 0;
    virtual void zoom(double factor, Point focus) = 0;
    /// Steps of the wheel; positive moves the contents down.
    virtual void wheel(int steps) = 0;
  };

  explicit Gestures(Target &target) : target_(target) {}

  bool touch_mode = false;
  /// The other side has a touch screen: a finger held down stays down there.
  bool remote_touch = false;

  void begin(long id, Point p);
  void update(long id, Point p);
  void end(long id);
  /// The system took the touches away.
  void cancel();

 private:
  enum State {
    Idle,
    Down,      // one finger, still in place
    Pointer,   // one finger moving the pointer
    Dragging,  // the same with the left button held
    Held,      // a long press was made; the rest of the touch means nothing
    Two,       // two fingers, still in place
    Picture,   // two fingers moving the picture
    Wheel,     // three fingers
    Over,      // fingers left from a gesture that ended
  };
  struct Finger {
    Point start, now;
  };
  void hold(bool down);
  void longPress();
  void startOneFinger(Point p);
  void startPicture();
  Point middle() const;
  double spread() const;

  Target &target_;
  State state_ = Idle;
  std::map<long, Finger> fingers_;
  bool held_ = false;       // the left button is down because of us
  bool second_tap_ = false;  // this touch follows a tap closely
  Point last_tap_{-1000, -1000};
  Point last_middle_;
  double last_spread_ = 0;
  double wheel_ = 0;
  Timer long_press_, release_;
};
}  // namespace core
