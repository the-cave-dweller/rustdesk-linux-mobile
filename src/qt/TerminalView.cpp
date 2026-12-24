#include "TerminalView.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputMethod>
#include <QPainter>
#include <cmath>
#include <glib.h>

#include "Keys.h"

TerminalView::TerminalView() {
  setAcceptedMouseButtons(Qt::LeftButton);
  setAcceptTouchEvents(true);
  setActiveFocusOnTab(true);
  setOpaquePainting(true);
  setFillColor(QColor(0x1e1e1e));
  typing_.text = [this](const std::string &t) {
    scroll_ = 0;
    if (auto *x = terminal()) x->type(t);
  };
  typing_.named = [this](const std::string &n) {
    const std::string k = core::terminalKey(n);
    auto *x = terminal();
    if (k.empty() || !x) return false;
    scroll_ = 0;
    x->key(k);
    return true;
  };
  measure();
}

void TerminalView::setSession(SessionBridge *session) {
  session_ = session;
  if (session_) connect(session_, &SessionBridge::shellsChanged, this, [this] { update(); });
  fit();
  Q_EMIT sessionChanged();
}

void TerminalView::setTyping(bool on) {
  if (on) forceActiveFocus();
  if (on != typing_.shown) {
    typing_.shown = on;
    setFlag(ItemAcceptsInputMethod, on);
    updateInputMethod();
    Q_EMIT typingChanged();
  }
  if (on) {
    QGuiApplication::inputMethod()->show();
  } else {
    QGuiApplication::inputMethod()->hide();
  }
}

static QFont cellFont(int size) {
  QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  f.setPixelSize(size);
  f.setStyleHint(QFont::Monospace);
  return f;
}

void TerminalView::measure() {
  const QFontMetricsF m(cellFont(size_));
  cell_w_ = m.horizontalAdvance(QStringLiteral("MMMMMMMMMM")) / 10, cell_h_ = std::ceil(m.height());
}

void TerminalView::fit() {
  if (width() < 10 || height() < 10) return;
  if (auto *t = terminal()) t->resize(int(height() / cell_h_), int(width() / cell_w_));
  update();
}

void TerminalView::geometryChange(const QRectF &now, const QRectF &before) {
  QQuickPaintedItem::geometryChange(now, before);
  fit();
}

void TerminalView::paint(QPainter *p) {
  auto *t = terminal() ? terminal()->screen() : nullptr;
  if (!t) return;
  const int above = int(scroll_);
  const double ascent = QFontMetricsF(cellFont(size_)).ascent();
  for (int row = 0; row < t->rows; ++row) {
    const core::Terminal::Line line = t->line(row - above);
    const double y = row * cell_h_;
    for (size_t c = 0; c < line.size(); ++c)
      if (!line[c].default_bg) p->fillRect(QRectF(double(c) * cell_w_, y, std::max(1, line[c].width) * cell_w_ + 0.5, cell_h_), QColor(line[c].bg));
    for (size_t c = 0; c < line.size();) {
      const auto &first = line[c];
      if (first.text.empty() || first.text == " ") {
        ++c;
        continue;
      }
      // Letters of the same look together; anything that is not plain ASCII by
      // itself, as its width may not be the one of a cell.
      auto plain = [](const core::Terminal::Cell &x) { return x.text.size() == 1 && x.width == 1; };
      std::string text = first.text;
      size_t end = c + 1;
      if (plain(first))
        while (end < line.size() && (plain(line[end]) || line[end].text.empty()) && line[end].fg == first.fg && line[end].default_fg == first.default_fg &&
               line[end].bold == first.bold && line[end].italic == first.italic && line[end].underline == first.underline && line[end].strike == first.strike)
          text += line[end].text.empty() ? " " : line[end].text, ++end;
      QFont f = cellFont(size_);
      f.setBold(first.bold), f.setItalic(first.italic), f.setUnderline(first.underline), f.setStrikeOut(first.strike);
      p->setFont(f);
      p->setPen(first.default_fg ? QColor(0xdadada) : QColor(first.fg));
      p->drawText(QPointF(double(c) * cell_w_, y + ascent), QString::fromStdString(text));
      c = end;
    }
  }
  if (t->cursor_visible && !t->over && t->cursor_row + above < t->rows)
    p->fillRect(QRectF(t->cursor_column * cell_w_, (t->cursor_row + above) * cell_h_, cell_w_, cell_h_), QColor(102, 178, 255, 165));
}

void TerminalView::scrollBy(double lines) {
  auto *t = terminal() ? terminal()->screen() : nullptr;
  scroll_ = std::clamp(scroll_ + lines, 0.0, t ? double(t->history.size()) : 0.0);
  update();
}

void TerminalView::dragged(double y) {
  if (std::abs(y - start_) > 8) moved_ = true;
  const double lines = std::trunc((y - from_) / cell_h_);
  if (lines == 0) return;
  from_ += lines * cell_h_;
  scrollBy(lines);
}

// One finger looks back, two change the size of the letters.
void TerminalView::touchEvent(QTouchEvent *e) {
  const auto &points = e->points();
  if (points.size() >= 2) {
    const double spread = QLineF(points[0].position(), points[1].position()).length();
    if (points[0].state() == QEventPoint::Pressed || points[1].state() == QEventPoint::Pressed || spread_ <= 0) {
      spread_ = std::max(1.0, spread), size_before_ = size_;
    } else if (const int size = int(std::clamp(size_before_ * spread / spread_, 7.0, 32.0)); size != size_) {
      size_ = size;
      measure(), fit();
    }
    moved_ = true;
  } else if (!points.isEmpty()) {
    const QEventPoint &p = points[0];
    if (p.state() == QEventPoint::Pressed) from_ = start_ = p.position().y(), moved_ = false, spread_ = 0;
    if (p.state() == QEventPoint::Updated && spread_ <= 0) dragged(p.position().y());
    if (p.state() == QEventPoint::Released && !moved_) setTyping(true);
  }
  setKeepTouchGrab(true);
  e->accept();
}

void TerminalView::mousePressEvent(QMouseEvent *e) { from_ = start_ = e->position().y(), moved_ = false; }
void TerminalView::mouseMoveEvent(QMouseEvent *e) { dragged(e->position().y()); }
void TerminalView::mouseReleaseEvent(QMouseEvent *) {
  if (!moved_) setTyping(true);
}
void TerminalView::wheelEvent(QWheelEvent *e) { scrollBy(e->angleDelta().y() / 40.0); }

void TerminalView::keyPressEvent(QKeyEvent *e) {
  auto *t = terminal();
  if (!t) return;
  const bool ctrl = e->modifiers() & Qt::ControlModifier, alt = e->modifiers() & Qt::AltModifier, shift = e->modifiers() & Qt::ShiftModifier;
  if (ctrl && shift && e->key() == Qt::Key_V) return t->paste(QGuiApplication::clipboard()->text().toStdString());
  if (ctrl) t->ctrl = true;
  if (alt) t->alt = true;
  bool used;
  if ((ctrl || alt) && Typing::name(e->key()).empty() && e->key() >= 0x20 && e->key() < 0x7f) {
    // The text of Ctrl+C is a control character already: say the letter.
    typing_.text(std::string(1, char(shift ? e->key() : g_ascii_tolower(char(e->key())))));
    used = true;
  } else {
    used = typing_.key(e);
  }
  if (!used && (ctrl || alt)) t->ctrl = t->alt = false;
  e->setAccepted(used);
}
