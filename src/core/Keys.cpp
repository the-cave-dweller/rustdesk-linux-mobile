#include "Keys.h"

#include <cctype>
#include <map>

#include "Backend.h"

namespace core {
namespace {
struct Names {
  const char *session, *terminal;
};
const std::map<std::string, Names> &names() {
  static const std::map<std::string, Names> all = {
      {"BackSpace", {"VK_BACK", "Backspace"}}, {"Return", {"VK_RETURN", "Enter"}}, {"KP_Enter", {"VK_RETURN", "Enter"}},
      {"Tab", {"VK_TAB", "Tab"}},              {"ISO_Left_Tab", {"VK_TAB", "Tab"}}, {"Escape", {"VK_ESCAPE", "Esc"}},
      {"Delete", {"VK_DELETE", "Del"}},        {"Insert", {"VK_INSERT", "Ins"}},   {"Home", {"VK_HOME", "Home"}},
      {"End", {"VK_END", "End"}},              {"Page_Up", {"VK_PRIOR", "PgUp"}},  {"Page_Down", {"VK_NEXT", "PgDn"}},
      {"Left", {"VK_LEFT", "Left"}},           {"Right", {"VK_RIGHT", "Right"}},   {"Up", {"VK_UP", "Up"}},
      {"Down", {"VK_DOWN", "Down"}},           {"Menu", {"Apps", ""}},             {"Print", {"VK_SNAPSHOT", ""}},
      {"Pause", {"VK_PAUSE", ""}}};
  return all;
}
bool isFunction(const std::string &n) { return n.size() > 1 && n.size() < 4 && n[0] == 'F' && std::isdigit(static_cast<unsigned char>(n[1])); }

KeyCap cap(const char *text, const char *key, bool pc = false) {
  KeyCap k;
  k.text = text, k.key = key, k.pc = pc;
  return k;
}
KeyCap arrow(const char *icon, const char *key) {
  KeyCap k;
  k.icon = icon, k.key = key;
  return k;
}
}  // namespace

std::string sessionKey(const std::string &n) {
  auto found = names().find(n);
  return found != names().end() ? found->second.session : isFunction(n) ? "VK_" + n : "";
}
std::string terminalKey(const std::string &n) {
  auto found = names().find(n);
  return found != names().end() ? found->second.terminal : isFunction(n) ? n : "";
}

std::vector<KeyCap> functionKeys() {
  std::vector<KeyCap> all;
  for (int i = 1; i <= 12; ++i) {
    const std::string f = "F" + std::to_string(i);
    all.push_back(cap(f.c_str(), ("VK_" + f).c_str()));
  }
  all[0].line = true;
  return all;
}

std::vector<KeyCap> moreKeys(bool mac, bool pc) {
  std::vector<KeyCap> all;
  for (KeyCap k : {cap("Esc", "VK_ESCAPE"), cap("Tab", "VK_TAB"), cap("Home", "VK_HOME"), cap("End", "VK_END"), cap("Ins", "VK_INSERT"),
                   cap("Del", "VK_DELETE"), cap("PgUp", "VK_PRIOR"), cap("PgDn", "VK_NEXT"), cap("PrtScr", "VK_SNAPSHOT", true),
                   cap("ScrollLock", "VK_SCROLL", true), cap("Pause", "VK_PAUSE", true), cap("Menu", "Apps", true), cap("Enter", "VK_ENTER")}) {
    k.text = tr(k.text);
    if (pc || !k.pc) all.push_back(k);
  }
  all[0].line = true;
  const size_t arrows = all.size();
  for (const KeyCap &k : {arrow("left", "VK_LEFT"), arrow("up", "VK_UP"), arrow("down", "VK_DOWN"), arrow("right", "VK_RIGHT")}) all.push_back(k);
  all[arrows].line = true;
  for (const char *c : {"C", "V", "S"}) {
    KeyCap k = cap(((mac ? "Cmd+" : "Ctrl+") + std::string(c)).c_str(), ("VK_" + std::string(c)).c_str());
    k.combined = true;
    all.push_back(k);
  }
  return all;
}

std::vector<KeyCap> terminalKeys() {
  std::vector<KeyCap> all = {cap("Esc", "Esc"), cap("Tab", "Tab"), cap("Ctrl", "Ctrl"), cap("Alt", "Alt"), arrow("left", "Left"), arrow("up", "Up"),
                             arrow("down", "Down"), arrow("right", "Right"), cap("Home", "Home"), cap("End", "End"), cap("PgUp", "PgUp"), cap("PgDn", "PgDn")};
  for (const char *c : {"/", "-", "|", "~"}) {
    KeyCap k = cap(c, c);
    k.writes = true;
    all.push_back(k);
  }
  return all;
}
}  // namespace core
