#include "RemoteScreen.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <cmath>
#include <cstring>

#include "Keys.h"

namespace {
// The pointer of a system that has not said its shape yet.
QImage arrow() {
  QImage i(48, 72, QImage::Format_ARGB32_Premultiplied);
  i.fill(Qt::transparent);
  QPainter p(&i);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(3, 3);
  p.translate(1, 1);
  static const QPointF shape[] = {{0, 0}, {0, 16}, {4, 12.5}, {6.5, 18}, {9, 17}, {6.5, 11.5}, {11.5, 11.5}};
  p.setPen(QPen(Qt::white, 2));
  p.setBrush(Qt::black);
  p.drawPolygon(shape, 7);
  p.setPen(Qt::NoPen);
  p.drawPolygon(shape, 7);
  return i;
}

// Pieces of the virtual mouse that do not touch each other: each one is a
// picture that is only made again when it looks different, not when it moves.
struct Patch {
  std::vector<core::Figure> figures;  // from the corner of `box`
  QRectF box;
  double density = 0;
  QSGImageNode *node = nullptr;
};

struct Node : QSGNode {
  QSGRectangleNode *paper = nullptr;
  QSGImageNode *picture = nullptr, *pointer = nullptr, *tip = nullptr;
  QSGNode *mouse = nullptr;
  std::vector<Patch> patches;
};

QRectF boxOf(const core::Figure &f) {
  double l = 1e9, t = 1e9, r = -1e9, b = -1e9;
  auto see = [&](core::Point p) { l = std::min(l, p.x), t = std::min(t, p.y), r = std::max(r, p.x), b = std::max(b, p.y); };
  for (const auto &x : f.steps) {
    if (x.kind == core::Figure::Step::Close) continue;
    see(x.a);
    if (x.kind == core::Figure::Step::Curve) see(x.b), see(x.c);
  }
  return QRectF(QPointF(l, t), QPointF(r, b)).adjusted(-f.width - 1, -f.width - 1, f.width + 1, f.width + 1);
}

std::vector<Patch> patchesOf(const std::vector<core::Figure> &figures) {
  std::vector<Patch> all;
  for (const auto &f : figures) {
    Patch p;
    p.box = boxOf(f), p.figures = {f};
    // Joined, in their order, with the ones that it touches.
    std::vector<Patch> apart;
    Patch joined;
    for (Patch &o : all) {
      if (!o.box.intersects(p.box)) {
        apart.push_back(std::move(o));
        continue;
      }
      joined.box = joined.box.isNull() ? o.box : joined.box.united(o.box);
      joined.figures.insert(joined.figures.end(), o.figures.begin(), o.figures.end());
    }
    joined.box = joined.box.isNull() ? p.box : joined.box.united(p.box);
    joined.figures.push_back(f);
    apart.push_back(std::move(joined));
    all = std::move(apart);
  }
  for (Patch &p : all)
    for (auto &f : p.figures)
      for (auto &x : f.steps)
        for (core::Point *c : {&x.a, &x.b, &x.c}) c->x -= p.box.x(), c->y -= p.box.y();
  return all;
}

bool alike(const Patch &a, const Patch &b) {
  auto near = [](core::Point p, core::Point q) { return std::abs(p.x - q.x) < 0.01 && std::abs(p.y - q.y) < 0.01; };
  if (a.density != b.density || a.figures.size() != b.figures.size()) return false;
  for (size_t i = 0; i < a.figures.size(); ++i) {
    const auto &f = a.figures[i], &g = b.figures[i];
    if (f.fill != g.fill || f.line != g.line || f.width != g.width || f.steps.size() != g.steps.size()) return false;
    for (size_t j = 0; j < f.steps.size(); ++j)
      if (f.steps[j].kind != g.steps[j].kind || !near(f.steps[j].a, g.steps[j].a) || !near(f.steps[j].b, g.steps[j].b) || !near(f.steps[j].c, g.steps[j].c)) return false;
  }
  return true;
}

QImage paint(const Patch &p) {
  QImage image((p.box.size() * p.density).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.scale(image.width() / p.box.width(), image.height() / p.box.height());
  using Step = core::Figure::Step;
  auto point = [](core::Point c) { return QPointF(c.x, c.y); };
  for (const auto &f : p.figures) {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const auto &x : f.steps) {
      if (x.kind == Step::Move) path.moveTo(point(x.a));
      if (x.kind == Step::Line) path.lineTo(point(x.a));
      if (x.kind == Step::Curve) path.cubicTo(point(x.a), point(x.b), point(x.c));
      if (x.kind == Step::Close) path.closeSubpath();
    }
    if (f.fill) painter.fillPath(path, QColor::fromRgba(f.fill));
    if (f.line) painter.strokePath(path, QPen(QColor::fromRgba(f.line), f.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  }
  return image;
}
}  // namespace

RemoteScreen::RemoteScreen() {
  setFlag(ItemHasContents);
  setAcceptedMouseButtons(Qt::AllButtons);
  setAcceptTouchEvents(true);
  setAcceptHoverEvents(true);
  setActiveFocusOnTab(true);
  setClip(true);
  typing_.text = [this](const std::string &t) {
    if (auto *s = live()) s->type(t);
  };
  typing_.named = [this](const std::string &n) {
    const std::string k = core::sessionKey(n);
    auto *s = live();
    if (k.empty() || !s) return false;
    s->key(k);
    return true;
  };
}

RemoteScreen::~RemoteScreen() {
  if (session_) session_->setScreen(nullptr);
}

void RemoteScreen::setSession(SessionBridge *session) {
  session_ = session;
  if (session_) session_->setScreen(this);
  place();
  Q_EMIT sessionChanged();
}

void RemoteScreen::setCovered(double covered) {
  if (covered == covered_) return;
  covered_ = covered;
  place();
  Q_EMIT coveredChanged();
}

void RemoteScreen::setTyping(bool on) {
  if (on) forceActiveFocus();
  if (on != typing_.shown) {
    typing_.shown = on;
    setFlag(ItemAcceptsInputMethod, on);
    updateInputMethod();
    Q_EMIT typingChanged();
  }
  // Again even when it was shown: the person may have put it away by hand.
  if (on) {
    QGuiApplication::inputMethod()->show();
  } else {
    QGuiApplication::inputMethod()->hide();
  }
}

void RemoteScreen::place() {
  auto *s = live();
  if (!s || width() < 1 || height() < 1) return;
  s->canvas.setView(width(), std::max(40.0, height() - covered_), window() ? window()->effectiveDevicePixelRatio() : 1, covered_);
  s->mouse.setView(width(), height());
}

void RemoteScreen::geometryChange(const QRectF &now, const QRectF &before) {
  QQuickItem::geometryChange(now, before);
  place();
  update();
}

void RemoteScreen::itemChange(ItemChange change, const ItemChangeData &data) {
  QQuickItem::itemChange(change, data);
  if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) place();
}

// Drawing -------------------------------------------------------------------------

void RemoteScreen::setPicture(GBytes *rgba, int width, int height) {
  // QImage's const-data constructor retains the native lease until the last
  // reader is gone, even if the scene graph still has a copy of the image.
  const auto *data = static_cast<const uchar *>(g_bytes_get_data(rgba, nullptr));
  picture_ = QImage(data, width, height, qsizetype(width) * 4, QImage::Format_RGBX8888,
                    [](void *p) { g_bytes_unref(static_cast<GBytes *>(p)); }, g_bytes_ref(rgba));
  new_picture_ = true;
  update();
}

void RemoteScreen::pointerChanged() {
  auto *s = live();
  const core::Shape *shape = s ? s->shape() : nullptr;
  pointer_ = shape && shape->width > 0 ? QImage(shape->rgba.data(), shape->width, shape->height, shape->width * 4, QImage::Format_RGBA8888).copy() : QImage();
  new_pointer_ = new_tip_ = true;
  update();
}

QSGNode *RemoteScreen::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
  auto *n = static_cast<Node *>(old);
  if (!n) {
    n = new Node;
    n->paper = window()->createRectangleNode();
    n->paper->setColor(Qt::black);
    n->appendChildNode(n->paper);
    new_picture_ = !picture_.isNull(), new_pointer_ = new_tip_ = true;
  }
  n->paper->setRect(boundingRect());
  auto *s = live();
  // Reduced to less than this, letters are only read with mipmaps.
  const double real = s ? s->canvas.picture().w * window()->effectiveDevicePixelRatio() / std::max(1, picture_.width()) : 1;
  const bool small = real < 0.6;
  if ((new_picture_ || small != small_) && !picture_.isNull()) {
    new_picture_ = false, small_ = small;
    if (!n->picture) {
      n->picture = window()->createImageNode();
      n->picture->setOwnsTexture(true);
      n->insertChildNodeAfter(n->picture, n->paper);
    }
    QQuickWindow::CreateTextureOptions how = QQuickWindow::TextureIsOpaque;
    if (small) how |= QQuickWindow::TextureHasMipmaps;
    n->picture->setTexture(window()->createTextureFromImage(picture_, how));
    n->picture->setMipmapFiltering(small ? QSGTexture::Linear : QSGTexture::None);
    n->picture->setSourceRect(QRectF(picture_.rect()));
  }
  if (!s || !n->picture) return n;
  const core::Rect at = s->canvas.picture();
  n->picture->setFiltering(real > 3 ? QSGTexture::Nearest : QSGTexture::Linear);
  n->picture->setRect(QRectF(at.x, at.y, at.w, at.h));

  const core::Drawing mouse = s->mouse.drawing();
  const bool shows = !s->pointerHidden() && s->target().kind == core::Kind::Desktop;
  if (new_pointer_ || !n->pointer) {
    new_pointer_ = false;
    if (!n->pointer) {
      n->pointer = window()->createImageNode();
      n->pointer->setOwnsTexture(true);
      n->pointer->setFiltering(QSGTexture::Linear);
      n->appendChildNode(n->pointer);
    }
    const QImage image = pointer_.isNull() ? arrow() : pointer_;
    n->pointer->setTexture(window()->createTextureFromImage(image));
    n->pointer->setSourceRect(QRectF(image.rect()));
  }
  const core::Point p = s->canvas.pointerOnScreen();
  const core::Shape *shape = s->shape();
  auto put = [&](QSGImageNode *node, core::Point at, double scale) {
    if (!shape || pointer_.isNull()) return node->setRect(QRectF(at.x - 1, at.y - 1, 16, 24));
    // Never smaller than a pointer that can be seen.
    scale = std::max(scale, 12.0 / std::max({1, shape->width, shape->height}));
    node->setRect(QRectF(at.x - shape->hot_x * scale, at.y - shape->hot_y * scale, shape->width * scale, shape->height * scale));
  };
  // The virtual mouse has it at its tip already.
  if (shows && !(mouse.pointer && std::hypot(p.x - mouse.tip.x, p.y - mouse.tip.y) <= 3)) {
    put(n->pointer, p, s->canvas.scale());
  } else {
    n->pointer->setRect(QRectF());
  }

  if (!n->mouse) n->mouse = new QSGNode, n->appendChildNode(n->mouse);
  auto patches = patchesOf(mouse.figures);
  while (n->patches.size() > patches.size()) {
    n->mouse->removeChildNode(n->patches.back().node);
    delete n->patches.back().node;
    n->patches.pop_back();
  }
  n->patches.resize(patches.size());
  for (size_t i = 0; i < patches.size(); ++i) {
    Patch &before = n->patches[i], &now = patches[i];
    now.density = window()->effectiveDevicePixelRatio(), now.node = before.node;
    if (!now.node) {
      now.node = window()->createImageNode();
      now.node->setOwnsTexture(true);
      now.node->setFiltering(QSGTexture::Linear);
      n->mouse->appendChildNode(now.node);
    }
    if (!before.node || !alike(before, now)) {
      const QImage image = paint(now);
      now.node->setTexture(window()->createTextureFromImage(image));
      now.node->setSourceRect(QRectF(image.rect()));
    }
    now.node->setRect(now.box);
    before = std::move(now);
  }
  if (mouse.pointer && (new_tip_ || !n->tip)) {
    new_tip_ = false;
    if (!n->tip) {
      n->tip = window()->createImageNode();
      n->tip->setOwnsTexture(true);
      n->tip->setFiltering(QSGTexture::Linear);
      n->appendChildNode(n->tip);
    }
    const QImage image = pointer_.isNull() ? arrow() : pointer_;
    n->tip->setTexture(window()->createTextureFromImage(image));
    n->tip->setSourceRect(QRectF(image.rect()));
  }
  if (n->tip) {
    if (mouse.pointer) {
      put(n->tip, mouse.tip, mouse.scale);
    } else {
      n->tip->setRect(QRectF());
    }
  }
  return n;
}

// Fingers and mouse -------------------------------------------------------------------

void RemoteScreen::touchEvent(QTouchEvent *e) {
  auto *s = live();
  if (!s) return;
  if (e->type() == QEvent::TouchCancel) {
    s->fingersGone();
    return;
  }
  for (const QEventPoint &p : e->points()) {
    const core::Point at{p.position().x(), p.position().y()};
    if (p.state() == QEventPoint::Pressed) {
      forceActiveFocus();
      s->fingerDown(p.id(), at);
    } else if (p.state() == QEventPoint::Updated) {
      s->fingerMoved(p.id(), at);
    } else if (p.state() == QEventPoint::Released) {
      s->fingerUp(p.id());
    }
  }
  setKeepTouchGrab(true);
  e->accept();
}

void RemoteScreen::touchUngrabEvent() {
  if (auto *s = live()) s->fingersGone();
}

static const bool mouse_is_finger = qEnvironmentVariableIsSet("RUSTDESK_MOBILE_MOUSE_AS_FINGER");

static const char *nameOf(Qt::MouseButton b) {
  return b == Qt::LeftButton ? "left" : b == Qt::RightButton ? "right" : b == Qt::MiddleButton ? "wheel" : b == Qt::BackButton ? "back" : b == Qt::ForwardButton ? "forward" : nullptr;
}

void RemoteScreen::mousePressEvent(QMouseEvent *e) {
  auto *s = live();
  forceActiveFocus();
  if (!s) return;
  if (mouse_is_finger) return s->fingerDown(0, {e->position().x(), e->position().y()});
  if (const char *b = nameOf(e->button())) s->button(b, true);
}

void RemoteScreen::mouseReleaseEvent(QMouseEvent *e) {
  auto *s = live();
  if (!s) return;
  if (mouse_is_finger) return s->fingerUp(0);
  if (const char *b = nameOf(e->button())) s->button(b, false);
}

void RemoteScreen::mouseMoveEvent(QMouseEvent *e) {
  auto *s = live();
  if (!s) return;
  const core::Point p{e->position().x(), e->position().y()};
  if (mouse_is_finger) return s->fingerMoved(0, p);
  s->hover(p);
}

void RemoteScreen::hoverMoveEvent(QHoverEvent *e) {
  if (auto *s = live(); s && !mouse_is_finger) s->hover({e->position().x(), e->position().y()});
}

void RemoteScreen::wheelEvent(QWheelEvent *e) {
  auto *s = live();
  if (!s) return;
  scroll_ += QPointF(e->angleDelta()) / 120;
  const int x = int(std::trunc(scroll_.x())), y = int(std::trunc(scroll_.y()));
  scroll_ -= QPointF(x, y);
  if (x || y) s->wheel(x, y);
}

// Keys -----------------------------------------------------------------------------------

bool RemoteScreen::physical(QKeyEvent *e, bool down) {
  auto *s = live();
  if (!s || !s->mayControl() || !e->nativeScanCode()) return false;
  // Bits of the keyboard map: Caps Lock and, in every map in use, Num Lock.
  s->physicalKey(int(e->nativeScanCode()), down, e->nativeModifiers() & 2, e->nativeModifiers() & 16);
  return true;
}

void RemoteScreen::keyPressEvent(QKeyEvent *e) {
  // While the keyboard of the phone is asked for, its keys come by their
  // meaning: their codes belong to a layout of its own.
  const bool combined = e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
  e->setAccepted(typing_.shown && !combined ? typing_.key(e) : physical(e, true));
}

void RemoteScreen::keyReleaseEvent(QKeyEvent *e) {
  // The dispatcher repeats a held key as pairs of releases and presses.
  e->setAccepted(typing_.shown || e->isAutoRepeat() || physical(e, false));
}

void RemoteScreen::focusInEvent(QFocusEvent *) {
  if (auto *s = live()) s->focus(true);
}
void RemoteScreen::focusOutEvent(QFocusEvent *) {
  if (auto *s = live()) s->focus(false);
}
