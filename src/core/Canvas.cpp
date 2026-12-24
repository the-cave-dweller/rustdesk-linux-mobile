#include "Canvas.h"

namespace core {
namespace {
// How far the fingers may zoom, against the scale that shows it all.
constexpr double kLargest = 4.0, kSmallest = 0.5;
}  // namespace

void Canvas::setView(double width, double height, double density, double top) {
  if (width_ == width && height_ == height && density_ == density && top_ == top) return;
  const bool turned = (width_ > height_) != (width > height);
  const bool first = width_ <= 0;
  width_ = width, height_ = height, density_ = density > 0 ? density : 1, top_ = top;
  if (first || turned || !touched) {
    applyStyle();
  } else {
    centre();
  }
  notify();
}

void Canvas::setDisplay(Rect display) {
  if (display.x == display_.x && display.y == display_.y && display.w == display_.w && display.h == display_.h) return;
  const bool moved = display.x != display_.x || display.y != display_.y;
  display_ = display;
  if (moved || !display.holds(pointer_)) pointer_ = {display.x + 1, display.y + 1};
  applyStyle();
  notify();
}

void Canvas::setStyle(const std::string &style, double custom_scale) {
  style_ = style;
  custom_ = custom_scale > 0 ? custom_scale : 1;
  applyStyle();
  notify();
}

void Canvas::reset() {
  pointer_ = {display_.x, display_.y};
  if (send_move) send_move(pointer_.x, pointer_.y);
  applyStyle();
  notify();
}

void Canvas::applyStyle() {
  touched = false;
  if (display_.w <= 0 || display_.h <= 0 || width_ <= 0 || height_ <= 0) return;
  if (style_ == "original") {
    scale_ = 1 / density_;
  } else if (style_ == "custom") {
    scale_ = custom_ / density_;
  } else {
    scale_ = std::min(width_ / display_.w, height_ / display_.h);
  }
  centre();
}

// In the middle where it fits; where it does not, with the pointer in sight.
void Canvas::centre() {
  const double w = display_.w * scale_, h = display_.h * scale_;
  x_ = (width_ - w) / 2;
  y_ = (height_ - h) / 2;
  if (w > width_) x_ = std::clamp((display_.x - pointer_.x) * scale_ + width_ / 2, width_ - w, 0.0);
  if (h > height_) y_ = std::clamp((display_.y - pointer_.y) * scale_ + height_ / 2, height_ - h, 0.0);
}

void Canvas::restore() {
  if (!kept_) return;
  kept_ = false;
  x_ = kept_x_, y_ = kept_y_, scale_ = kept_scale_;
  notify();
}

void Canvas::pan(double dx, double dy) {
  if (locked) return;
  x_ += dx, y_ += dy;
  touched = true;
  notify();
}

void Canvas::zoom(double factor, Point focus) {
  if (locked || display_.w <= 0) return;
  const double fit = std::min(width_ / display_.w, height_ / display_.h);
  const double before = scale_;
  scale_ = std::clamp(scale_ * factor, std::min(fit * kSmallest, before), std::max({fit * kLargest, kLargest / density_, before}));
  x_ = focus.x - (focus.x - x_) / before * scale_;
  y_ = focus.y - top_ - (focus.y - y_ - top_) / before * scale_;
  touched = true;
  notify();
}

Rect Canvas::visible() const {
  return {display_.x - x_ / scale_, display_.y - y_ / scale_, width_ / scale_, height_ / scale_};
}

Point Canvas::pointerOnScreen() const {
  return {(pointer_.x - display_.x) * scale_ + x_, (pointer_.y - display_.y) * scale_ + y_ + top_};
}

Point Canvas::toRemote(Point s) const {
  return {(s.x - x_) / scale_ + display_.x, (s.y - y_ - top_) / scale_ + display_.y};
}

bool Canvas::inPicture(Point s) const {
  const Point p = toRemote(s);
  return display_.holds(p) && visible().holds(p);
}

void Canvas::remoteMoved(double x, double y) {
  pointer_ = {x, y};
  notify();
}

void Canvas::movePointer(double x, double y) {
  pointer_ = {x, y};
  if (send_move) send_move(x, y);
  notify();
}

bool Canvas::moveTo(Point s) {
  if (!inPicture(s)) return false;
  const Point p = toRemote(s);
  movePointer(p.x, p.y);
  return true;
}

void Canvas::pointAt(Point s) {
  const Point p = toRemote(s);
  if (display_.w > 0)
    movePointer(std::clamp(p.x, display_.x, std::max(display_.x, display_.right() - 1)), std::clamp(p.y, display_.y, std::max(display_.y, display_.bottom() - 1)));
}
void Canvas::hover(Point s) {
  const Point p = toRemote(s);
  // A picture larger than the screen moves with the mouse, so that all of it
  // can be reached.
  const double w = display_.w * scale_, h = display_.h * scale_;
  if (w > width_ && width_ > 0) x_ = s.x - w * (s.x / width_);
  if (h > height_ && height_ > 0) y_ = (s.y - top_) - h * ((s.y - top_) / height_);
  movePointer(std::clamp(p.x, display_.x, std::max(display_.x, display_.right() - 1)),
              std::clamp(p.y, display_.y, std::max(display_.y, display_.bottom() - 1)));
}

void Canvas::push(double dx, double dy) {
  if (display_.w <= 0) return;
  dx /= scale_, dy /= scale_;
  const Rect seen = visible();
  // One axis at a time: past the middle of the screen the picture moves instead
  // of the pointer, while there is picture left on that side.
  auto axis = [](double at, double d, double from, double size, double start, double length) {
    struct {
      double by;
      bool picture;
    } r{d, false};
    const double middle = from + size / 2, end = from + size;
    if (d > 0) {
      const double left = start + length - end;
      r.picture = at + d > middle && left > 0;
      r.by = std::min(d, r.picture ? left : std::max(0.0, end - at));
    } else if (d < 0) {
      const double left = start - from;
      r.picture = at + d < middle && left < 0;
      r.by = std::max(d, r.picture ? left : std::min(0.0, from - at));
    }
    return r;
  };
  const auto h = axis(pointer_.x, dx, seen.x, seen.w, display_.x, display_.w);
  const auto v = axis(pointer_.y, dy, seen.y, seen.h, display_.y, display_.h);
  const double x = std::clamp(pointer_.x + h.by, display_.x, display_.right() - 1);
  const double y = std::clamp(pointer_.y + v.by, display_.y, display_.bottom() - 1);
  const double mx = x - pointer_.x, my = y - pointer_.y;
  if (mx == 0 && my == 0) return;
  if (h.picture) x_ -= mx * scale_;
  if (v.picture) y_ -= my * scale_;
  movePointer(x, y);
}

void Canvas::drag(double dx, double dy) {
  const Rect seen = visible();
  const double left = std::max(display_.x, seen.x), right = std::min(display_.right(), seen.right());
  const double top = std::max(display_.y, seen.y), bottom = std::min(display_.bottom(), seen.bottom());
  if (right < left || bottom < top) return;
  movePointer(std::clamp(pointer_.x + dx / scale_, left, right), std::clamp(pointer_.y + dy / scale_, top, bottom));
}
}  // namespace core
