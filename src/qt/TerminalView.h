// The cells of a terminal of the other side.
#pragma once
#include <QPointer>
#include <QQuickPaintedItem>

#include "SessionBridge.h"
#include "Typing.h"

class TerminalView : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(SessionBridge *session READ session WRITE setSession NOTIFY sessionChanged)
  Q_PROPERTY(bool typing READ typing WRITE setTyping NOTIFY typingChanged)
 public:
  TerminalView();
  SessionBridge *session() const { return session_; }
  void setSession(SessionBridge *session);
  bool typing() const { return typing_.shown; }
  void setTyping(bool on);
  void paint(QPainter *painter) override;

 Q_SIGNALS:
  void sessionChanged();
  void typingChanged();

 protected:
  void geometryChange(const QRectF &now, const QRectF &before) override;
  void touchEvent(QTouchEvent *e) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void inputMethodEvent(QInputMethodEvent *e) override { typing_.input(e); }
  QVariant inputMethodQuery(Qt::InputMethodQuery q) const override { return Typing::query(q, typing_.shown, boundingRect()); }

 private:
  core::Terminal *terminal() const { return session_ && !session_->over() ? session_->terminal().get() : nullptr; }
  void measure();
  void fit();
  void scrollBy(double lines);
  void dragged(double y);

  QPointer<SessionBridge> session_;
  Typing typing_;
  int size_ = 13;  // of the letters
  double cell_w_ = 8, cell_h_ = 16;
  double scroll_ = 0;  // lines above the last screen
  double from_ = 0, start_ = 0, spread_ = 0;
  int size_before_ = 0;
  bool moved_ = false;
};
