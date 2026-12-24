#include "Gestures.h"

#include <cmath>

namespace core {
namespace {
constexpr int kLongPress = 500;      // ms
constexpr int kRemoteHold = 150;     // ms, before a finger held here is held there
constexpr int kDoubleTap = 220;      // ms between a tap and the next touch
constexpr double kSlop = 10;         // logical pixels a finger may move and still be in place
constexpr double kTwoSlop = 8;       // the same for two fingers
constexpr double kDoubleTapNear = 60;
constexpr double kWheelStep = 14;    // logical pixels for a step of the wheel
double distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

void Gestures::hold(bool down) {
  if (held_ == down) return;
  held_ = down;
  target_.press(Left, down);
}

Point Gestures::middle() const {
  Point m;
  for (const auto &[id, f] : fingers_) m.x += f.now.x, m.y += f.now.y;
  if (!fingers_.empty()) m.x /= fingers_.size(), m.y /= fingers_.size();
  return m;
}

double Gestures::spread() const {
  const Point m = middle();
  double s = 0;
  for (const auto &[id, f] : fingers_) s += distance(f.now, m);
  return fingers_.empty() ? 0 : s / fingers_.size();
}

void Gestures::begin(long id, Point p) {
  fingers_[id] = {p, p};
  long_press_.stop();
  if (state_ == Over || state_ == Held) return;

  if (fingers_.size() == 1) {
    // In mouse mode a tap leaves the button down for a moment: if a finger comes
    // back and moves, it drags. That is how touchpads do it, and it does not
    // cost the wait of a double tap for each click.
    second_tap_ = release_.running() && distance(p, last_tap_) < kDoubleTapNear;
    release_.stop();
    if (!second_tap_) hold(false);
    state_ = Down;
    long_press_.once(touch_mode && remote_touch ? kRemoteHold : kLongPress, [this] { longPress(); });
    return;
  }
  // More fingers: what the first one was doing ends there.
  release_.stop();
  hold(false);
  if (fingers_.size() == 2) {
    state_ = Two;
  } else if (fingers_.size() == 3) {
    state_ = Wheel;
    wheel_ = 0;
  }
  last_middle_ = middle();
  last_spread_ = spread();
}

void Gestures::longPress() {
  if (state_ != Down || fingers_.empty()) return;
  const Point p = fingers_.begin()->second.start;
  if (touch_mode) {
    if (!target_.moveTo(p)) return;
    if (remote_touch) {
      hold(true);
      state_ = Dragging;
      return;
    }
  } else if (second_tap_) {
    state_ = Dragging;  // the button is still down from the tap
    return;
  }
  hold(false);
  target_.press(Right, true);
  target_.press(Right, false);
  state_ = Held;
}

void Gestures::startOneFinger(Point p) {
  long_press_.stop();
  if (touch_mode) {
    // From where the finger landed, not from where it is by now.
    if (!target_.moveTo(p)) {
      state_ = Over;
      return;
    }
    hold(true);
    state_ = Dragging;
  } else {
    state_ = second_tap_ ? Dragging : Pointer;
  }
}

void Gestures::startPicture() {
  state_ = Picture;
  last_middle_ = middle();
  last_spread_ = spread();
}

void Gestures::update(long id, Point p) {
  auto found = fingers_.find(id);
  if (found == fingers_.end()) return;
  const Point before = found->second.now;
  found->second.now = p;
  const double dx = p.x - before.x, dy = p.y - before.y;
  switch (state_) {
    case Down:
      if (distance(p, found->second.start) < kSlop) return;
      startOneFinger(found->second.start);
      if (state_ == Dragging && touch_mode) target_.drag(p.x - found->second.start.x, p.y - found->second.start.y);
      break;
    case Pointer:
      target_.push(dx, dy);
      break;
    case Dragging:
      if (touch_mode) {
        target_.drag(dx, dy);
      } else {
        target_.push(dx, dy);
      }
      break;
    case Two: {
      const bool moved = distance(middle(), last_middle_) > kTwoSlop || std::abs(spread() - last_spread_) > kTwoSlop;
      if (moved) startPicture();
      break;
    }
    case Picture: {
      const Point m = middle();
      const double s = spread();
      target_.pan(m.x - last_middle_.x, m.y - last_middle_.y);
      if (last_spread_ > 1 && s > 1) target_.zoom(s / last_spread_, m);
      last_middle_ = m;
      last_spread_ = s;
      break;
    }
    case Wheel: {
      const Point m = middle();
      wheel_ += m.y - last_middle_.y;
      last_middle_ = m;
      const int steps = static_cast<int>(wheel_ / kWheelStep);
      if (steps && !remote_touch) target_.wheel(steps);
      wheel_ -= steps * kWheelStep;
      break;
    }
    default:
      break;
  }
}

void Gestures::end(long id) {
  auto found = fingers_.find(id);
  if (found == fingers_.end()) return;
  const Finger finger = found->second;
  fingers_.erase(found);
  long_press_.stop();
  const State was = state_;
  switch (was) {
    case Down:
      last_tap_ = finger.start;
      if (touch_mode) {
        if (target_.moveTo(finger.start)) {
          target_.press(Left, true);
          target_.press(Left, false);
        }
      } else if (second_tap_) {
        // The end of the first click and the second one: a double click.
        hold(false);
        target_.press(Left, true);
        target_.press(Left, false);
      } else {
        hold(true);
        release_.once(kDoubleTap, [this] { hold(false); });
      }
      break;
    case Dragging:
      hold(false);
      break;
    case Two:
      if (!touch_mode) {
        target_.press(Right, true);
        target_.press(Right, false);
      }
      break;
    default:
      break;
  }
  // A finger that stays after the others does not start something new.
  state_ = fingers_.empty() ? Idle : Over;
}

void Gestures::cancel() {
  long_press_.stop();
  release_.stop();
  hold(false);
  fingers_.clear();
  state_ = Idle;
}
}  // namespace core
