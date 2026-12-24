// The keys a phone lacks, as the bars over a remote screen and a terminal
// show them, and the names that the core gives to the ones of a keyboard.
#pragma once
#include <string>
#include <vector>

namespace core {
struct KeyCap {
  std::string text, icon;
  std::string key;       // for Session::key or Terminal::key
  bool line = false;     // starts another line
  bool pc = false;       // only for Windows and Linux
  bool combined = false; // with Ctrl, or Cmd on a Mac
  bool writes = false;   // a character, for Terminal::type
};
std::vector<KeyCap> functionKeys();
std::vector<KeyCap> moreKeys(bool mac, bool pc);
std::vector<KeyCap> terminalKeys();

/// From the names of X11 (BackSpace, Page_Up, F5) to the ones of the core
/// (VK_BACK…) and of core::Terminal (Backspace…). Empty when it has none.
std::string sessionKey(const std::string &x11);
std::string terminalKey(const std::string &x11);
}  // namespace core
