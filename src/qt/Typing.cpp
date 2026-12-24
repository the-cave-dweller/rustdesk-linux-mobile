#include "Typing.h"

#include <map>

void Typing::input(QInputMethodEvent *e) {
  // A keyboard that corrects words takes letters back before it writes again.
  if (e->replacementStart() < 0)
    for (int i = 0; i < std::min(e->replacementLength(), 200); ++i) named("BackSpace");
  if (!e->commitString().isEmpty()) text(e->commitString().toStdString());
  e->accept();
}

std::string Typing::name(int key) {
  static const std::map<int, const char *> names = {
      {Qt::Key_Backspace, "BackSpace"}, {Qt::Key_Return, "Return"}, {Qt::Key_Enter, "KP_Enter"}, {Qt::Key_Tab, "Tab"}, {Qt::Key_Backtab, "ISO_Left_Tab"},
      {Qt::Key_Escape, "Escape"}, {Qt::Key_Delete, "Delete"}, {Qt::Key_Insert, "Insert"}, {Qt::Key_Home, "Home"}, {Qt::Key_End, "End"},
      {Qt::Key_PageUp, "Page_Up"}, {Qt::Key_PageDown, "Page_Down"}, {Qt::Key_Left, "Left"}, {Qt::Key_Right, "Right"}, {Qt::Key_Up, "Up"},
      {Qt::Key_Down, "Down"}, {Qt::Key_Menu, "Menu"}, {Qt::Key_Print, "Print"}, {Qt::Key_Pause, "Pause"}};
  if (key >= Qt::Key_F1 && key <= Qt::Key_F12) return "F" + std::to_string(key - Qt::Key_F1 + 1);
  auto found = names.find(key);
  return found == names.end() ? "" : found->second;
}

bool Typing::key(QKeyEvent *e) {
  if (const std::string n = name(e->key()); !n.empty()) return named(n);
  const QString t = e->text();
  if (t.isEmpty() || !t[0].isPrint()) return false;
  text(t.toStdString());
  return true;
}

QVariant Typing::query(Qt::InputMethodQuery query, bool shown, const QRectF &where) {
  switch (query) {
    case Qt::ImEnabled: return shown;
    case Qt::ImHints: return int(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase | Qt::ImhSensitiveData);
    case Qt::ImCursorRectangle: return QRectF(0, where.height() - 1, 1, 1);
    case Qt::ImSurroundingText:
    case Qt::ImCurrentSelection: return QString();
    case Qt::ImCursorPosition:
    case Qt::ImAnchorPosition: return 0;
    default: return QVariant();
  }
}
