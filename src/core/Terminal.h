// Terminals of the other side: libvterm keeps the screen, the interface draws it.
#pragma once
#include <vterm.h>

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "Model.h"

namespace core {
class Session;

class Terminal {
 public:
  struct Cell {
    std::string text;  // empty after a wide one
    uint32_t fg = 0, bg = 0;  // 0xRRGGBB
    bool default_fg = true, default_bg = true;
    bool bold = false, italic = false, underline = false, strike = false;
    int width = 1;
  };
  using Line = std::vector<Cell>;

  /// One shell: a tab.
  class Screen {
   public:
    Screen(Terminal &owner, int id, int rows, int columns);
    ~Screen();
    int id;
    bool opened = false, over = false;
    std::string title;
    int rows, columns;
    int cursor_row = 0, cursor_column = 0;
    bool cursor_visible = true;
    std::deque<Line> history;
    /// A line of the screen; negative ones are of the history.
    Line line(int row) const;
    /// All of it, with the history, to be copied.
    std::string allText() const;
    void write(const std::string &bytes);

   private:
    friend class Terminal;
    Terminal &owner_;
    VTerm *vt_;
    VTermScreen *screen_;
    Cell cell(const VTermScreenCell &c) const;
  };

  explicit Terminal(Session &session);
  void ready();
  void onEvent(const json &e);
  void resize(int rows, int columns);

  std::vector<std::unique_ptr<Screen>> screens;
  int current = 0;
  Screen *screen() { return current < int(screens.size()) ? screens[current].get() : nullptr; }
  void open();
  void select(int index);
  void closeCurrent();

  void type(const std::string &text);
  /// Esc, Tab, Up, Home, F1… by name.
  void key(const std::string &name);
  void paste(const std::string &text);
  bool ctrl = false, alt = false;  // held for the next key
  Signal changed;

 private:
  void send(int id, const std::string &bytes);
  static void output(const char *s, size_t len, void *user);
  Session &session_;
  int rows_ = 24, columns_ = 80, last_id_ = 0;
  bool ready_ = false;
};
}  // namespace core
