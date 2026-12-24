#include "Terminal.h"

#include <glib.h>

#include <algorithm>
#include <map>

#include "Session.h"

namespace core {
namespace {
constexpr size_t kHistory = 5000;

std::string utf8(const uint32_t *chars) {
  std::string s;
  for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && chars[i] && chars[i] != uint32_t(-1); ++i) {
    char b[6];
    s.append(b, g_unichar_to_utf8(chars[i], b));
  }
  return s;
}
}  // namespace

Terminal::Screen::Screen(Terminal &owner, int id, int rows, int columns) : id(id), rows(rows), columns(columns), owner_(owner) {
  vt_ = vterm_new(rows, columns);
  vterm_set_utf8(vt_, 1);
  vterm_output_set_callback(vt_, &Terminal::output, this);
  screen_ = vterm_obtain_screen(vt_);
  static const VTermScreenCallbacks callbacks = [] {
    VTermScreenCallbacks c{};
    c.movecursor = [](VTermPos pos, VTermPos, int visible, void *u) {
      auto *s = static_cast<Screen *>(u);
      s->cursor_row = pos.row, s->cursor_column = pos.col, s->cursor_visible = visible;
      return 1;
    };
    c.settermprop = [](VTermProp prop, VTermValue *v, void *u) {
      auto *s = static_cast<Screen *>(u);
      if (prop == VTERM_PROP_CURSORVISIBLE) s->cursor_visible = v->boolean;
      if (prop == VTERM_PROP_TITLE) {
        if (v->string.initial) s->title.clear();
        s->title.append(v->string.str, v->string.len);
      }
      return 1;
    };
    c.sb_pushline = [](int cols, const VTermScreenCell *cells, void *u) {
      auto *s = static_cast<Screen *>(u);
      Line line;
      for (int i = 0; i < cols; ++i) line.push_back(s->cell(cells[i]));
      s->history.push_back(std::move(line));
      if (s->history.size() > kHistory) s->history.pop_front();
      return 1;
    };
    return c;
  }();
  vterm_screen_set_callbacks(screen_, &callbacks, this);
  vterm_screen_enable_altscreen(screen_, 1);
  // The colours of the terminal of the Android app; the blue of libvterm can
  // hardly be read on black.
  static const uint32_t palette[] = {0x000000, 0xcd3131, 0x0dbc79, 0xe5e510, 0x2472c8, 0xbc3fbc, 0x11a8cd, 0xe5e5e5,
                                     0x666666, 0xf14c4c, 0x23d18b, 0xf5f543, 0x3b8eea, 0xd670d6, 0x29b8db, 0xffffff};
  for (int i = 0; i < 16; ++i) {
    VTermColor c;
    vterm_color_rgb(&c, palette[i] >> 16, palette[i] >> 8, palette[i]);
    vterm_state_set_palette_color(vterm_obtain_state(vt_), i, &c);
  }
  vterm_screen_reset(screen_, 1);
}

Terminal::Screen::~Screen() { vterm_free(vt_); }

Terminal::Cell Terminal::Screen::cell(const VTermScreenCell &c) const {
  Cell r;
  r.text = utf8(c.chars);
  r.width = c.width;
  r.bold = c.attrs.bold, r.italic = c.attrs.italic, r.underline = c.attrs.underline, r.strike = c.attrs.strike;
  auto colour = [this](VTermColor v) {
    vterm_screen_convert_color_to_rgb(screen_, &v);
    return uint32_t(v.rgb.red) << 16 | uint32_t(v.rgb.green) << 8 | v.rgb.blue;
  };
  r.default_fg = VTERM_COLOR_IS_DEFAULT_FG(&c.fg), r.default_bg = VTERM_COLOR_IS_DEFAULT_BG(&c.bg);
  r.fg = colour(c.fg), r.bg = colour(c.bg);
  if (c.attrs.reverse) {
    std::swap(r.fg, r.bg);
    // The colours of the page are not known here: say them.
    if (r.default_bg || r.default_fg) {
      const bool fg = r.default_fg, bg = r.default_bg;
      if (bg) r.fg = 0x1e1e1e;
      if (fg) r.bg = 0xdadada;
    }
    r.default_fg = r.default_bg = false;
  }
  return r;
}

Terminal::Line Terminal::Screen::line(int row) const {
  if (row < 0) {
    const int at = int(history.size()) + row;
    return at >= 0 ? history[at] : Line{};
  }
  Line l;
  for (int c = 0; c < columns; ++c) {
    VTermScreenCell cell_;
    if (!vterm_screen_get_cell(screen_, {row, c}, &cell_)) break;
    l.push_back(cell(cell_));
  }
  return l;
}

std::string Terminal::Screen::allText() const {
  std::string all;
  for (int row = -int(history.size()); row < rows; ++row) {
    std::string text;
    for (const Cell &c : line(row)) text += c.text.empty() ? (c.width ? " " : "") : c.text;
    const size_t end = text.find_last_not_of(' ');
    all += (end == std::string::npos ? "" : text.substr(0, end + 1)) + "\n";
  }
  while (all.size() > 1 && all[all.size() - 2] == '\n') all.pop_back();
  return all;
}

void Terminal::Screen::write(const std::string &bytes) {
  vterm_input_write(vt_, bytes.data(), bytes.size());
  vterm_screen_flush_damage(screen_);
}

Terminal::Terminal(Session &session) : session_(session) {}

void Terminal::output(const char *s, size_t len, void *user) {
  auto *screen = static_cast<Screen *>(user);
  screen->owner_.send(screen->id, std::string(s, len));
}

void Terminal::send(int id, const std::string &bytes) {
  // In order, so not on threads.
  if (ready_) session_.ask("session_send_terminal_input", id, bytes);
}

void Terminal::ready() {
  ready_ = true;
  if (screens.empty()) {
    open();
  } else {
    for (auto &s : screens)
      if (!s->over) session_.ask("session_open_terminal", s->id, s->rows, s->columns);
  }
}

void Terminal::open() {
  screens.push_back(std::make_unique<Screen>(*this, ++last_id_, rows_, columns_));
  current = int(screens.size()) - 1;
  if (ready_) session_.ask("session_open_terminal", last_id_, rows_, columns_);
  changed();
}

void Terminal::select(int index) {
  if (index < 0 || index >= int(screens.size())) return;
  current = index;
  resize(rows_, columns_);
  changed();
}

void Terminal::closeCurrent() {
  Screen *s = screen();
  if (!s) return;
  if (!s->over) session_.ask("session_close_terminal", s->id);
  screens.erase(screens.begin() + current);
  current = std::max(0, std::min(current, int(screens.size()) - 1));
  if (screens.empty()) return session_.close();
  changed();
}

void Terminal::resize(int rows, int columns) {
  rows_ = std::max(2, rows), columns_ = std::max(8, columns);
  Screen *s = screen();
  if (!s || (s->rows == rows_ && s->columns == columns_)) return;
  s->rows = rows_, s->columns = columns_;
  vterm_set_size(s->vt_, rows_, columns_);
  vterm_screen_flush_damage(s->screen_);
  if (ready_ && s->opened) session_.ask("session_resize_terminal", s->id, rows_, columns_);
  changed();
}

void Terminal::onEvent(const json &e) {
  const std::string type = text(e, "type");
  const int id = number(e, "terminal_id");
  Screen *s = nullptr;
  for (auto &o : screens)
    if (o->id == id) s = o.get();
  if (!s) return;
  if (type == "opened") {
    s->opened = isTrue(e, "success");
    if (!s->opened) {
      s->write(tr("Failed to open terminal") + ": " + text(e, "message") + "\r\n");
      s->over = true;
    } else {
      session_.ask("session_resize_terminal", s->id, s->rows, s->columns);
    }
  } else if (type == "data") {
    gsize size = 0;
    guchar *bytes = g_base64_decode(text(e, "data").c_str(), &size);
    s->write(std::string(reinterpret_cast<char *>(bytes), size));
    g_free(bytes);
  } else if (type == "closed") {
    s->write("\r\n[" + tr("Terminal exited") + " " + text(e, "exit_code") + "]\r\n");
    s->over = true;
  } else if (type == "error") {
    s->write("\r\n" + text(e, "message") + "\r\n");
  }
  changed();
}

void Terminal::type(const std::string &t) {
  Screen *s = screen();
  if (!s || t.empty()) return;
  const int m = (ctrl ? VTERM_MOD_CTRL : 0) | (alt ? VTERM_MOD_ALT : 0);
  for (const char *p = t.c_str(); *p; p = g_utf8_next_char(p)) {
    const gunichar c = g_utf8_get_char(p);
    if (c == '\n' || c == '\r') {
      vterm_keyboard_key(s->vt_, VTERM_KEY_ENTER, VTermModifier(m));
    } else {
      vterm_keyboard_unichar(s->vt_, c, VTermModifier(m));
    }
  }
  if (ctrl || alt) ctrl = alt = false, changed();
}

void Terminal::key(const std::string &name) {
  static const std::map<std::string, VTermKey> keys = {
      {"Enter", VTERM_KEY_ENTER}, {"Tab", VTERM_KEY_TAB},     {"Backspace", VTERM_KEY_BACKSPACE}, {"Esc", VTERM_KEY_ESCAPE},
      {"Up", VTERM_KEY_UP},       {"Down", VTERM_KEY_DOWN},   {"Left", VTERM_KEY_LEFT},           {"Right", VTERM_KEY_RIGHT},
      {"Ins", VTERM_KEY_INS},     {"Del", VTERM_KEY_DEL},     {"Home", VTERM_KEY_HOME},           {"End", VTERM_KEY_END},
      {"PgUp", VTERM_KEY_PAGEUP}, {"PgDn", VTERM_KEY_PAGEDOWN}};
  Screen *s = screen();
  if (!s) return;
  const int m = (ctrl ? VTERM_MOD_CTRL : 0) | (alt ? VTERM_MOD_ALT : 0);
  if (name.size() > 1 && name[0] == 'F' && g_ascii_isdigit(name[1])) {
    vterm_keyboard_key(s->vt_, VTermKey(VTERM_KEY_FUNCTION(std::atoi(name.c_str() + 1))), VTermModifier(m));
  } else if (auto found = keys.find(name); found != keys.end()) {
    vterm_keyboard_key(s->vt_, found->second, VTermModifier(m));
  }
  if (ctrl || alt) ctrl = alt = false, changed();
}

void Terminal::paste(const std::string &t) {
  Screen *s = screen();
  if (!s) return;
  // What is pasted must not be able to end the paste and run as typed.
  std::string clean;
  for (char c : t)
    if (c != '\x1b') clean += c == '\n' ? '\r' : c;
  vterm_keyboard_start_paste(s->vt_);
  send(s->id, clean);
  vterm_keyboard_end_paste(s->vt_);
}
}  // namespace core
