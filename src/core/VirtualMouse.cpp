#include "VirtualMouse.h"

#include <glib.h>

#include "Backend.h"
#include "Options.h"

namespace core {
namespace {
constexpr char kOn[] = "show-virtual-mouse", kSize[] = "virtual-mouse-scale", kStick[] = "show-virtual-joystick";

// The measures of floating_mouse.dart, at a scale of one.
constexpr double kWidth = 112, kHeight = 138, kBodyX = 14, kBodyY = 18, kBodyWidth = 80, kBodyHeight = 120;
constexpr double kTop = 55, kColumn = 22, kNotchWidth = 25, kNotchHeight = 10, kRing = 48;
constexpr int kDots = 60;
constexpr uint32_t kGrey = 0xb39e9e9e, kLight = 0xb3ffffff, kDown = 0xb32196f3, kSolid = 0xff9e9e9e;
constexpr double kExpandX = 84, kExpandY = 12;
// And of floating_mouse_widgets.dart.
constexpr double kEdge = 25, kWheelWidth = 50, kWheelArrow = 55, kWheelMiddle = 52, kWheelHeight = 2 * kWheelArrow + kWheelMiddle;
constexpr double kBottom = 15, kBetween = 40, kButtonWidth = 55, kButtonHeight = 40, kStickRadius = 50, kThumb = 20;
constexpr uint32_t kGlass = 0x66000000, kBorder = 0xb3ffffff, kThumbColour = 0xe6ffffff;
constexpr double kSlop = 8;  // of a finger that means to stay

constexpr double kPi = 3.14159265358979323846;
double length(Point p) { return std::hypot(p.x, p.y); }
bool near(double a, double b, double by) { return std::abs(a - b) < by; }
}  // namespace

// Figures -----------------------------------------------------------------------

void Figure::arc(Point c, double rx, double ry, double from, double to, bool first) {
  const int parts = std::max(1, int(std::ceil(std::abs(to - from) / (kPi / 2) - 1e-9)));
  const double step = (to - from) / parts, k = 4.0 / 3 * std::tan(step / 4);
  auto at = [&](double t) { return Point{c.x + rx * std::cos(t), c.y + ry * std::sin(t)}; };
  steps.push_back({first ? Step::Move : Step::Line, at(from), {}, {}});
  for (int i = 0; i < parts; ++i) {
    const double t = from + i * step, u = t + step;
    const Point p = at(t), q = at(u);
    steps.push_back({Step::Curve, {p.x - k * rx * std::sin(t), p.y + k * ry * std::cos(t)}, {q.x + k * rx * std::sin(u), q.y - k * ry * std::cos(u)}, q});
  }
}
Figure Figure::circle(Point c, double r) {
  Figure f;
  f.arc(c, r, r, 0, 2 * kPi, true);
  f.close();
  return f;
}
Figure Figure::box(Rect r, double tl, double tr, double br, double bl) {
  Figure f;
  f.arc({r.x + tl, r.y + tl}, tl, tl, kPi, 1.5 * kPi, true);
  f.arc({r.right() - tr, r.y + tr}, tr, tr, -kPi / 2, 0);
  f.arc({r.right() - br, r.bottom() - br}, br, br, 0, kPi / 2);
  f.arc({r.x + bl, r.bottom() - bl}, bl, bl, kPi / 2, kPi);
  f.close();
  return f;
}
Figure Figure::path(std::vector<Point> points) {
  Figure f;
  for (size_t i = 0; i < points.size(); ++i) f.steps.push_back({i ? Step::Line : Step::Move, points[i], {}, {}});
  return f;
}

// What the person chose -----------------------------------------------------------

bool VirtualMouse::on() { return options::local(kOn) == "Y"; }
bool VirtualMouse::stick() { return options::local(kStick) == "Y"; }
double VirtualMouse::size() {
  const double s = g_ascii_strtod(options::local(kSize).c_str(), nullptr);
  return s > 0 ? std::clamp(s, kLeast, kMost) : 1;
}
void VirtualMouse::setOn(bool on) {
  options::setLocal(kOn, on ? "Y" : "N");
  cancel();
  small_ = false;
  settle(), awake(), notify();
}
void VirtualMouse::setStick(bool on) {
  options::setLocal(kStick, on ? "Y" : "N");
  cancel(), notify();
}
void VirtualMouse::setSize(double size) {
  char s[G_ASCII_DTOSTR_BUF_SIZE];
  options::setLocal(kSize, g_ascii_dtostr(s, sizeof s, size));
  move(0, 0), notify();
}

void VirtualMouse::notify() {
  if (changed) changed();
}
bool VirtualMouse::visible() const { return width_ > 0 && on() && target_.wanted(); }

void VirtualMouse::setView(double width, double height) {
  if (width == width_ && height == height_) return;
  width_ = width, height_ = height;
  cancel();
  settle();
}

// Where everything goes in the beginning, and when the phone is turned.
void VirtualMouse::settle() {
  place_ = {(width_ - kWidth * scale()) / 2, (height_ - kHeight * scale()) / 2};
  loadButtons();
}

std::string VirtualMouse::placeKey(bool left) const {
  return std::string(left ? "l" : "r") + (width_ > height_ ? "l" : "p") + "-mouse-btn-pos";
}

void VirtualMouse::loadButtons() {
  for (const bool left : {true, false}) {
    Point p{left ? (width_ - 2 * kButtonWidth - kBetween) / 2 : (width_ + kBetween) / 2, height_ - kBottom - kButtonHeight};
    const json kept = call("get_local_flutter_option", placeKey(left));
    const json at = kept.is_string() ? parse(kept.get<std::string>()) : json();
    if (at.is_object() && at.value("x", json()).is_number() && at.value("y", json()).is_number()) p = {at["x"], at["y"]};
    p.x = std::clamp(p.x, 0.0, std::max(0.0, width_ - kButtonWidth)), p.y = std::clamp(p.y, 0.0, std::max(0.0, height_ - kButtonHeight));
    (left ? left_ : right_) = p;
  }
}

Rect VirtualMouse::wheelRect() const { return {width_ - kWheelWidth - kEdge, (height_ - kWheelHeight) / 2, kWheelWidth, kWheelHeight}; }
Rect VirtualMouse::buttonRect(bool left) const {
  const Point p = left ? left_ : right_;
  return {p.x, p.y, kButtonWidth, kButtonHeight};
}
Point VirtualMouse::stickCentre() const { return {kEdge + kStickRadius, std::min(height_ * 0.5 + kStickRadius * 1.5, height_ - kStickRadius - 4)}; }
Point VirtualMouse::origin() const {
  const double s = scale();
  return small_ ? place_ : Point{place_.x + kBodyX * s, place_.y + kBodyY * s};
}

// Fingers --------------------------------------------------------------------------

VirtualMouse::Part VirtualMouse::partAt(Point p) const {
  if (!visible()) return None;
  if (target_.touching()) {
    const double s = scale();
    const Point o = origin();
    const double x = (p.x - o.x) / s, y = (p.y - o.y) / s;
    if (small_) {
      const double extra = 8 / s;  // it is little for a finger
      return x >= -extra && y >= -extra && x <= kBodyWidth + extra && y <= kBodyHeight + extra ? Small : None;
    }
    if (near((p.x - place_.x) / s, kWidth - 9, 15) && near((p.y - place_.y) / s, 9, 15)) return Shut;
    if (x < 0 || y < -2 || x > kBodyWidth || y > kBodyHeight) return None;
    if (near(x, kBodyWidth / 2, kColumn / 2) && y < 65) return y < 17 ? Ring : y < 46 ? Middle : Ring;
    if (y <= kTop) return x < kBodyWidth / 2 ? Left : Right;
    return Body;
  }
  if (const Rect w = wheelRect(); w.holds(p)) return p.y < w.y + kWheelArrow ? WheelUp : p.y < w.y + kWheelArrow + kWheelMiddle ? WheelMiddle : WheelDown;
  if (buttonRect(true).holds(p)) return ButtonLeft;
  if (buttonRect(false).holds(p)) return ButtonRight;
  const Point c = stickCentre();
  if (stick() && length({p.x - c.x, p.y - c.y}) <= kStickRadius) return Stick;
  return None;
}

bool VirtualMouse::pressed(Part part) const {
  return std::any_of(fingers_.begin(), fingers_.end(), [part](auto &f) { return f.second.part == part; });
}

bool VirtualMouse::begin(long id, Point p) {
  const Part part = partAt(p);
  if (part == None) return false;
  Finger &f = fingers_[id];
  f = {part, p, p, false, false};
  awake();
  switch (part) {
    case Left:
    case Right:
    case Middle:
      target_.canvasOf().pointAt(place_);
      target_.press(part == Left ? "left" : part == Right ? "right" : "wheel", true);
      break;
    case Body:
      speed_ = 3;
      break;
    case Ring: {
      const Point o = origin();
      ring_ = {o.x + kBodyWidth * scale() / 2, o.y + kBodyHeight * scale() / 2};
      angle_ = int(std::lround(std::atan2(p.y - ring_.y, p.x - ring_.x) / (2 * kPi / kDots)));
      break;
    }
    case WheelUp:
    case WheelDown: {
      const int by = part == WheelUp ? 1 : -1;
      target_.wheel(by);
      repeat_.every(100, [this, by] { target_.wheel(by); });
      break;
    }
    case WheelMiddle:
      target_.press("wheel", true);
      break;
    case ButtonLeft:
    case ButtonRight:
      // Held for a while it is held there too, and another finger drags.
      (part == ButtonLeft ? hold_left_ : hold_right_).once(200, [this, id, part] {
        auto found = fingers_.find(id);
        if (found == fingers_.end() || found->second.moved) return;
        found->second.held = true;
        target_.press(part == ButtonLeft ? "left" : "right", true);
      });
      break;
    case Stick:
      update(id, p);
      rest_ = {};
      lean(1);
      stick_timer_.once(120, [this] {
        stick_timer_.every(20, [this] {
          if (stick_.x != 0 || stick_.y != 0) lean(3);
        });
      });
      break;
    default:
      break;
  }
  notify();
  return true;
}

void VirtualMouse::lean(double times) {
  const double dx = stick_.x / kStickRadius * times, dy = stick_.y / kStickRadius * times;
  if (!relative) return target_.push(dx, dy);
  rest_ = {rest_.x + dx * 3, rest_.y + dy * 3};
  const int x = int(rest_.x), y = int(rest_.y);
  rest_ = {rest_.x - x, rest_.y - y};
  if (x || y) target_.pushRelative(x, y);
}

bool VirtualMouse::update(long id, Point p) {
  auto found = fingers_.find(id);
  if (found == fingers_.end()) return false;
  Finger &f = found->second;
  const Point by{p.x - f.now.x, p.y - f.now.y};
  const bool still = !f.moved && length({p.x - f.start.x, p.y - f.start.y}) < kSlop;
  awake();
  switch (f.part) {
    case Left:
    case Right:
    case Middle:
    case Small:
      if (still) return true;
      f.moved = true, f.now = p;
      move(by.x, by.y);
      return true;
    case Body:
      f.moved = true, f.now = p;
      move(by.x, by.y);
      return true;
    case Ring: {
      const int now = int(std::lround(std::atan2(p.y - ring_.y, p.x - ring_.x) / (2 * kPi / kDots)));
      int turned = now - angle_;
      if (turned > kDots / 2) turned -= kDots;
      if (turned < -kDots / 2) turned += kDots;
      if (!turned) return true;
      angle_ = now;
      target_.wheel(turned > 0 ? -1 : 1);
      break;
    }
    case ButtonLeft:
    case ButtonRight: {
      if (still || f.held) return true;  // a finger that holds it may tremble
      f.moved = true, f.now = p;
      Point &at = f.part == ButtonLeft ? left_ : right_;
      at.x = std::clamp(at.x + by.x, std::min(kEdge, width_ - kButtonWidth), std::max(kEdge, width_ - kButtonWidth - kEdge));
      at.y = std::clamp(at.y + by.y, std::min(kBottom, height_ - kButtonHeight), std::max(kBottom, height_ - kButtonHeight - kBottom));
      break;
    }
    case Stick: {
      const Point c = stickCentre();
      stick_ = {p.x - c.x, p.y - c.y};
      if (const double far = length(stick_); far > kStickRadius) stick_ = {stick_.x / far * kStickRadius, stick_.y / far * kStickRadius};
      break;
    }
    default:
      return true;
  }
  f.now = p;
  notify();
  return true;
}

bool VirtualMouse::end(long id) {
  auto found = fingers_.find(id);
  if (found == fingers_.end()) return false;
  Finger f = found->second;
  fingers_.erase(found);
  switch (f.part) {
    case Shut:
      shrink(true);
      break;
    case Small:
      if (!f.moved) shrink(false);
      break;
    case ButtonLeft:
    case ButtonRight: {
      const char *name = f.part == ButtonLeft ? "left" : "right";
      (f.part == ButtonLeft ? hold_left_ : hold_right_).stop();
      if (f.moved) {
        const Point at = f.part == ButtonLeft ? left_ : right_;
        call("set_local_flutter_option", placeKey(f.part == ButtonLeft), json{{"x", at.x}, {"y", at.y}}.dump());
      } else if (!f.held) {
        target_.press(name, true), target_.press(name, false);
      }
      break;
    }
    default:
      break;
  }
  release(f);
  notify();
  return true;
}

// Lets go of what the finger was holding.
void VirtualMouse::release(Finger &f) {
  switch (f.part) {
    case Left:
    case Right:
    case Middle:
      target_.press(f.part == Left ? "left" : f.part == Right ? "right" : "wheel", false);
      stopRolling();
      break;
    case Body:
      speed_ = 1;
      break;
    case WheelUp:
    case WheelDown:
      if (!pressed(WheelUp) && !pressed(WheelDown)) repeat_.stop();
      break;
    case WheelMiddle:
      target_.press("wheel", false);
      break;
    case ButtonLeft:
    case ButtonRight:
      if (f.held) target_.press(f.part == ButtonLeft ? "left" : "right", false);
      f.held = false;
      break;
    case Stick:
      stick_ = {}, stick_timer_.stop();
      break;
    default:
      break;
  }
}

void VirtualMouse::cancel() {
  auto all = std::move(fingers_);
  fingers_.clear();
  hold_left_.stop(), hold_right_.stop();
  for (auto &[id, f] : all) release(f);
  stopRolling();
  if (!all.empty()) notify();
}

// The one of touch mode ---------------------------------------------------------------

// It leaves the way free when nobody touches it.
void VirtualMouse::awake() {
  shrink_.stop();
  if (!small_ && on()) shrink_.once(7000, [this] {
    if (fingers_.empty() && visible() && target_.touching()) shrink(true);
  });
}

void VirtualMouse::shrink(bool small) {
  if (small == small_) return;
  small_ = small;
  stopRolling();
  const double by = small ? 1 : -1;
  place_.x += by * kExpandX * size(), place_.y += by * kExpandY * size();
  move(0, 0);
  awake(), notify();
}

void VirtualMouse::move(double dx, double dy) {
  const double w = (small_ ? kBodyWidth : kWidth) * scale(), h = (small_ ? kBodyHeight : kHeight) * scale();
  const double right = std::max(0.0, width_ - w), bottom = std::max(0.0, height_ - h);
  const Point before = place_;
  place_ = {std::clamp(place_.x + dx, 0.0, right), std::clamp(place_.y + dy, 0.0, bottom)};
  if (small_ || !visible() || !target_.touching()) return notify();
  Canvas &canvas = target_.canvasOf();
  if (place_.x != before.x || place_.y != before.y) canvas.pointAt(place_);
  if (dx == 0 && dy == 0) return notify();

  // Against the edge of ours, the picture rolls under it while there is more
  // of it on that side. Near the end of the picture it has to be right at the
  // edge, as otherwise that end could not be aimed at.
  const Rect all = canvas.display();
  const Point there = canvas.pointer();
  const double step = 5 * canvas.scale();
  roll_x_ = roll_y_ = 0;
  auto axis = [](double place, double edge, double pointer, double end) {
    return near(place, edge, 2.01) && !near(pointer, end, 0.01) && (std::abs(end - pointer) >= 100 || near(place, edge, 0.01));
  };
  if (axis(place_.x, 0, there.x, all.x)) {
    roll_x_ = step;
  } else if (axis(place_.y, 0, there.y, all.y)) {
    roll_y_ = step;
  } else if (axis(place_.x, right, there.x, all.right() - 1)) {
    roll_x_ = -step;
  } else if (axis(place_.y, bottom, there.y, all.bottom() - 1)) {
    roll_y_ = -step;
  }
  if ((roll_x_ == 0 && roll_y_ == 0) || canvas.locked) {
    stopRolling();
  } else if (!rolling_.running()) {
    speed_ = 3;
    rolling_.every(30, [this] { roll(); });
  }
  notify();
}

void VirtualMouse::stopRolling() { roll_x_ = roll_y_ = 0, rolling_.stop(); }

void VirtualMouse::roll() {
  Canvas &canvas = target_.canvasOf();
  const Rect all = canvas.display();
  const double s = canvas.scale();
  auto limit = [s](double by, double at, double first, double last) {
    if (by > 0) return std::min(by, std::max(0.0, (at - first) * s));
    return std::max(by, std::min(0.0, (at - last) * s));
  };
  const Point there = canvas.toRemote(place_);
  const double dx = roll_x_ ? limit(roll_x_ * speed_, there.x, all.x, all.right() - 1) : 0;
  const double dy = roll_y_ ? limit(roll_y_ * speed_, there.y, all.y, all.bottom() - 1) : 0;
  if (!visible() || !target_.touching() || (std::abs(dx) < 0.01 && std::abs(dy) < 0.01)) return stopRolling();
  canvas.pan(dx, dy);
  canvas.pointAt(place_);
}

// The drawing ------------------------------------------------------------------------------

Drawing VirtualMouse::drawing() const {
  Drawing d;
  if (!visible()) return d;
  auto add = [&d](Figure f) -> Figure & { return d.figures.push_back(std::move(f)), d.figures.back(); };
  auto arrow = [&](Point c, double half, bool up, uint32_t colour, double w) {
    const double y = up ? half / 2 : -half / 2;
    add(Figure::path({{c.x - half, c.y + y}, {c.x, c.y - y}, {c.x + half, c.y + y}})).traced(colour, w);
  };
  auto lines = [&](Point c, double narrow, double wide, double apart, double thick, uint32_t colour) {
    for (int i = -1; i <= 1; ++i) {
      const double w = i ? narrow : wide;
      add(Figure::box({c.x - w / 2, c.y + i * apart - thick / 2, w, thick}, 0, 0, 0, 0)).filled(colour);
    }
  };

  if (target_.touching()) {
    const double s = scale();
    const Point o = origin();
    if (pressed(Ring)) {
      for (int i = 0; i < kDots; i += 3) {
        const double a = i * 2 * kPi / kDots;
        add(Figure::circle({ring_.x + kRing * s * std::cos(a), ring_.y + kRing * s * std::sin(a)}, 2.5)).filled(0xffbdbdbd);
      }
      const double a = angle_ * 2 * kPi / kDots;
      add(Figure::circle({ring_.x + kRing * s * std::cos(a), ring_.y + kRing * s * std::sin(a)}, 8)).filled(0xff2196f3);
      return d;
    }
    // Drawn larger while they are pressed.
    auto top = [&](bool left) {
      const bool down = pressed(left ? Left : Right);
      const double grow = down ? 1.2 : 1, w = 28 * grow - 0.5, x = left ? (down ? -2.8 : 0) : kBodyWidth - 28 * grow + (down ? 2.8 : 0) + 0.5;
      const Rect r{o.x + x * s, o.y + (down ? -3.2 : 0) * s, w * s, kTop * s};
      add(Figure::box(r, left ? 22 * s : 0, left ? 0 : 22 * s, 0, 0)).filled(down ? kDown : kGrey);
    };
    top(true), top(false);
    const Point column{o.x + (kBodyWidth - kColumn) / 2 * s, o.y - 2 * s};
    add(Figure::box({column.x, column.y, kColumn * s, 67 * s}, 11 * s, 11 * s, 11 * s, 11 * s)).filled(kGrey);
    const double cx = o.x + kBodyWidth / 2 * s, grow = pressed(Middle) ? 1.2 : 1;
    arrow({cx, column.y + 11 * s}, 4 * s, true, kLight, 1.8 * s);
    lines({cx, column.y + 33.5 * s}, 6 * s * grow, 8 * s * grow, 5 * s * grow, 2 * s * grow, kLight);
    arrow({cx, column.y + 56 * s}, 4 * s, false, kLight, 1.8 * s);
    // What it is held by, with a notch for the column.
    Figure body;
    const double y = o.y + (kTop + 1) * s, bottom = o.y + kBodyHeight * s, r = 40 * s;
    body.steps.push_back({Figure::Step::Move, {o.x, y}, {}, {}});
    body.arc({cx, y}, kNotchWidth / 2 * s, kNotchHeight * s, kPi, 0);
    body.steps.push_back({Figure::Step::Line, {o.x + kBodyWidth * s, y}, {}, {}});
    body.arc({o.x + kBodyWidth * s - r, bottom - r}, r, r, 0, kPi / 2);
    body.arc({o.x + r, bottom - r}, r, r, kPi / 2, kPi);
    body.close();
    add(body.filled(pressed(Body) ? kDown : kGrey));
    for (int i = -1; i <= 1; ++i)
      for (int j = 0; j < 2; ++j) add(Figure::circle({cx + i * 5 * s, o.y + (86 + j * 5) * s}, 1.5 * s)).filled(kLight);
    if (small_) return d;
    const Point shut{place_.x + (kWidth - 9) * s, place_.y + 9 * s};
    add(Figure::circle(shut, 7 * s)).filled(kSolid);
    add(Figure::path({{shut.x - 3 * s, shut.y - 3 * s}, {shut.x + 3 * s, shut.y + 3 * s}})).traced(0xffffffff, 1.4 * s);
    add(Figure::path({{shut.x + 3 * s, shut.y - 3 * s}, {shut.x - 3 * s, shut.y + 3 * s}})).traced(0xffffffff, 1.4 * s);
    d.pointer = true, d.tip = place_, d.scale = s;
    return d;
  }

  const Rect w = wheelRect();
  const double half = kWheelWidth / 2;
  add(Figure::box({w.x, w.y, w.w, w.h}, half, half, half, half)).filled(kGlass).traced(kBorder, 1);
  for (const double y : {w.y + kWheelArrow, w.y + kWheelArrow + kWheelMiddle}) add(Figure::path({{w.x, y}, {w.right(), y}})).traced(kBorder, 1);
  if (pressed(WheelUp)) add(Figure::box({w.x, w.y, w.w, kWheelArrow}, half, half, 0, 0)).filled(0).traced(kDown, 2);
  if (pressed(WheelMiddle)) add(Figure::box({w.x, w.y + kWheelArrow, w.w, kWheelMiddle}, 0, 0, 0, 0)).filled(0).traced(kDown, 2);
  if (pressed(WheelDown)) add(Figure::box({w.x, w.y + kWheelArrow + kWheelMiddle, w.w, kWheelArrow}, 0, 0, half, half)).filled(0).traced(kDown, 2);
  const double cx = w.x + half;
  arrow({cx, w.y + kWheelArrow / 2 + 2}, 9, true, kBorder, 3);
  lines({cx, w.y + w.h / 2}, 18, 24, 8, 2, kBorder);
  arrow({cx, w.bottom() - kWheelArrow / 2 - 2}, 9, false, kBorder, 3);

  if (stick()) {
    const Point c = stickCentre();
    add(Figure::circle(c, kStickRadius)).filled(kGlass).traced(pressed(Stick) ? kDown : kBorder, 1.5);
    add(Figure::circle({c.x + stick_.x, c.y + stick_.y}, kThumb)).filled(kThumbColour);
  }
  for (const bool left : {true, false}) {
    const Rect r = buttonRect(left);
    const double round = kButtonHeight / 2;
    add(Figure::box(r, left ? round : 0, left ? 0 : round, left ? 0 : round, left ? round : 0)).filled(kGlass).traced(pressed(left ? ButtonLeft : ButtonRight) ? kDown : kBorder, 1);
    // A little mouse, with the button that it is.
    const double mw = kButtonWidth * 0.45, mh = kButtonHeight * 0.75, mr = mw / 2, q = mr * 0.9;
    const Rect m{r.x + (r.w - mw) / 2, r.y + (r.h - mh) / 2, mw, mh};
    add(Figure::box(m, mr, mr, mr, mr)).filled(0xffffffff);
    const Point c{left ? m.x + q * 1.25 : m.right() - q * 1.25, m.y + q * 1.25};
    Figure quarter;
    quarter.steps.push_back({Figure::Step::Move, c, {}, {}});
    quarter.arc(c, q, q, left ? kPi : -kPi / 2, left ? 1.5 * kPi : 0);
    quarter.close();
    add(quarter.filled(0x99000000));
  }
  return d;
}
}  // namespace core
