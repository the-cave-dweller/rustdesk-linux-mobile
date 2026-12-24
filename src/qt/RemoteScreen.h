// The remote picture and its pointer. It takes the fingers as they come; what
// they mean is decided in core::Gestures.
#pragma once
#include <QImage>
#include <QPointer>
#include <QQuickItem>

#include "SessionBridge.h"
#include "Typing.h"

class RemoteScreen : public QQuickItem {
  Q_OBJECT
  Q_PROPERTY(SessionBridge *session READ session WRITE setSession NOTIFY sessionChanged)
  /// What the bar of keys covers above.
  Q_PROPERTY(double covered MEMBER covered_ WRITE setCovered NOTIFY coveredChanged)
  /// The keyboard of the phone.
  Q_PROPERTY(bool typing READ typing WRITE setTyping NOTIFY typingChanged)
 public:
  RemoteScreen();
  ~RemoteScreen() override;
  SessionBridge *session() const { return session_; }
  void setSession(SessionBridge *session);
  void setCovered(double covered);
  bool typing() const { return typing_.shown; }
  void setTyping(bool on);
  void setPicture(const uint8_t *rgba, int width, int height);
  void pointerChanged();

 Q_SIGNALS:
  void sessionChanged();
  void coveredChanged();
  void typingChanged();

 protected:
  QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
  void geometryChange(const QRectF &now, const QRectF &before) override;
  void itemChange(ItemChange change, const ItemChangeData &data) override;
  void touchEvent(QTouchEvent *e) override;
  void touchUngrabEvent() override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void hoverMoveEvent(QHoverEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void keyReleaseEvent(QKeyEvent *e) override;
  void focusInEvent(QFocusEvent *e) override;
  void focusOutEvent(QFocusEvent *e) override;
  void inputMethodEvent(QInputMethodEvent *e) override { typing_.input(e); }
  QVariant inputMethodQuery(Qt::InputMethodQuery q) const override { return Typing::query(q, typing_.shown, boundingRect()); }

 private:
  core::Session *live() const { return session_ && !session_->over() ? &session_->core() : nullptr; }
  void place();
  bool physical(QKeyEvent *e, bool down);

  QPointer<SessionBridge> session_;
  QImage picture_, pointer_;
  bool new_picture_ = false, new_pointer_ = false, new_tip_ = false, small_ = false;
  double covered_ = 0;
  Typing typing_;
  QPointF scroll_;
};
