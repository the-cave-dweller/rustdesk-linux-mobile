#include "Shortcuts.h"

#include <map>

#include "Options.h"

namespace core::shortcuts {
namespace {
constexpr char kKept[] = "keyboard-shortcuts";

json config() {
  json c = parse(options::local(kKept));
  if (!c.is_object()) c = json::object();
  return c;
}
void keep(const json &c) {
  options::setLocal(kKept, c.dump());
  call("main_reload_keyboard_shortcuts");
}

bool known(const std::string &id) {
  for (const Group &g : groups())
    for (const Action &a : g.actions)
      if (id == a.id) return true;
  return false;
}
std::string labelOf(const std::string &id) {
  for (const Group &g : groups())
    for (const Action &a : g.actions)
      if (id == a.id) return tr(a.label);
  return id;
}

json defaults() {
  json all = json::array();
  const json from = call("main_get_default_keyboard_shortcuts");
  for (const auto &b : from.is_string() ? parse(from.get<std::string>()) : json::array())
    if (known(text(b, "action"))) all.push_back(b);
  return all;
}

// Those that the core would understand; one that it does not would make it
// drop the rest.
json bindings(const json &c) {
  json all = json::array();
  const auto found = c.find("bindings");
  if (found == c.end() || !found->is_array()) return all;
  for (const auto &b : *found) {
    if (!b.is_object() || text(b, "action").empty() || text(b, "key").empty()) continue;
    const json mods = b.value("mods", json());
    bool good = mods.is_array();
    if (good)
      for (const auto &m : mods) good = good && (m == "primary" || m == "ctrl" || m == "alt" || m == "shift");
    if (good) all.push_back(b);
  }
  return all;
}

// The names of the keys by their code in evdev.
const std::map<int, std::string> &keys() {
  static const std::map<int, std::string> all = [] {
    std::map<int, std::string> k = {{28, "enter"}, {96, "enter"}, {14, "backspace"}, {15, "tab"}, {57, "space"}, {87, "f11"}, {88, "f12"},
                                    {110, "insert"}, {102, "home"}, {104, "page_up"}, {111, "delete"}, {107, "end"}, {109, "page_down"},
                                    {106, "arrow_right"}, {105, "arrow_left"}, {108, "arrow_down"}, {103, "arrow_up"}};
    auto row = [&k](int first, const std::string &letters) {
      for (char c : letters) k[first++] = std::string(1, c);
    };
    row(16, "qwertyuiop"), row(30, "asdfghjkl"), row(44, "zxcvbnm");
    for (int i = 0; i < 10; ++i) k[2 + i] = "digit" + std::to_string((i + 1) % 10), k[59 + i] = "f" + std::to_string(i + 1);
    return k;
  }();
  return all;
}

std::string display(const json &mods, const std::string &key) {
  static const std::map<std::string, std::string> names = {
      {"delete", "Del"}, {"backspace", "Backspace"}, {"enter", "Enter"}, {"tab", "Tab"}, {"space", "Space"}, {"arrow_left", "Left"},
      {"arrow_right", "Right"}, {"arrow_up", "Up"}, {"arrow_down", "Down"}, {"home", "Home"}, {"end", "End"}, {"page_up", "PgUp"},
      {"page_down", "PgDn"}, {"insert", "Ins"}};
  std::string s;
  for (const auto &[mod, name] : {std::pair{"primary", "Ctrl+"}, {"alt", "Alt+"}, {"shift", "Shift+"}})
    for (const auto &m : mods)
      if (m == mod) s += name;
  if (auto n = names.find(key); n != names.end()) return s + n->second;
  if (key.rfind("digit", 0) == 0) return s + key.substr(5);
  std::string upper = key;
  for (char &c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s + upper;
}
}  // namespace

const std::vector<Group> &groups() {
  static const std::vector<Group> all = {
      {"Monitor", nullptr, {{"switch_display_next", "Switch to next display"}, {"switch_display_prev", "Switch to previous display"}}},
      {"Control Actions", nullptr,
       {{"send_clipboard_keystrokes", "Send clipboard keystrokes"}, {"reset_canvas", "Reset canvas"}, {"send_ctrl_alt_del", "Insert Ctrl + Alt + Del"},
        {"restart_remote", "Restart remote device"}, {"insert_lock", "Insert Lock"}, {"toggle_block_input", "Block user input"}, {"refresh", "Refresh"},
        {"toggle_recording", "Toggle session recording"}}},
      {"Display", "View Mode", {{"view_mode_original", "Scale original"}, {"view_mode_adaptive", "Scale adaptive"}, {"view_mode_custom", "Scale custom"}}},
      {"Display", "Image Quality",
       {{"image_quality_best", "Good image quality"}, {"image_quality_balanced", "Balanced"}, {"image_quality_low", "Optimize reaction time"}}},
      {"Display", "Codec",
       {{"codec_auto", "Auto"}, {"codec_vp8", "VP8"}, {"codec_vp9", "VP9"}, {"codec_av1", "AV1"}, {"codec_h264", "H264"}, {"codec_h265", "H265"}}},
      {"Display", nullptr,
       {{"plug_out_all_virtual_displays", "Plug out all"}, {"toggle_show_remote_cursor", "Show remote cursor"}, {"toggle_follow_remote_cursor", "Follow remote cursor"},
        {"toggle_follow_remote_window", "Follow remote window focus"}, {"toggle_quality_monitor", "Show quality monitor"}, {"toggle_mute", "Mute"},
        {"toggle_disable_clipboard", "Disable clipboard"}, {"toggle_lock_after_session_end", "Lock after session end"},
        {"toggle_true_color", "True color (4:4:4)"}}},
      {"Privacy mode", nullptr, {{"privacy_mode_1", "privacy_mode_impl_mag_tip"}, {"privacy_mode_2", "privacy_mode_impl_virtual_display_tip"}}},
      {"Keyboard", nullptr,
       {{"toggle_view_only", "View Mode"}, {"toggle_swap_ctrl_cmd", "Swap control-command key"}, {"toggle_reverse_mouse_wheel", "Reverse mouse wheel"},
        {"toggle_swap_left_right_mouse", "swap-left-right-mouse"}}},
      {"Chat", nullptr, {{"toggle_chat", "Text chat"}, {"toggle_voice_call", "Voice call"}}},
  };
  return all;
}

bool enabled() { return config().value("enabled", json()) == true; }
bool passThrough() { return config().value("pass_through", json()) == true; }

void enable(bool on) {
  json c = config();
  c["enabled"] = on;
  c["bindings"] = on && !c.contains("bindings") ? defaults() : bindings(c);
  keep(c);
}
void setPassThrough(bool on) {
  json c = config();
  c["pass_through"] = on;
  keep(c);
}
void reset() {
  json c = config();
  c["bindings"] = defaults();
  keep(c);
}

std::string shown(const std::string &id) {
  for (const auto &b : bindings(config()))
    if (text(b, "action") == id) return display(b["mods"], text(b, "key"));
  return "";
}

// Takes the combination from who had it.
static void assign(const std::string &id, const json &mods, const std::string &key) {
  json c = config(), all = json::array();
  for (const auto &b : bindings(c))
    if (text(b, "action") != id && (key.empty() || text(b, "key") != key || b["mods"] != mods)) all.push_back(b);
  if (!key.empty()) all.push_back({{"action", id}, {"mods", mods}, {"key", key}});
  c["bindings"] = all;
  keep(c);
}

void edit(const Action &action, std::function<void()> done) {
  const std::string id = action.id, now = shown(id);
  Dialog d;
  d.tag = "shortcut";
  d.icon = "keyboard";
  d.title = tr(action.label);
  Item keys_;
  keys_.kind = Item::Keys, keys_.key = "keys", keys_.label = now, keys_.hint = tr("shortcut-recording-press-keys-tip");
  keys_.typed = [id](int code, Item::Held held) -> Choice {
    const auto key = keys().find(code - 8);
    json mods = json::array();  // in the order in which every RustDesk writes them
    if (held.ctrl) mods.push_back("primary");
    if (held.alt) mods.push_back("alt");
    if (held.shift) mods.push_back("shift");
    if (key == keys().end() || held.alt_graph) return {"", mods.empty() ? "" : display(mods, "") + "…"};
    std::string label = display(mods, key->second);
    for (const auto &b : bindings(config()))
      if (text(b, "action") != id && b["key"] == key->second && b["mods"] == mods) label += "\n" + tr("shortcut-already-bound-to") + ": " + labelOf(text(b, "action"));
    return {json{{"mods", mods}, {"key", key->second}}.dump(), label};
  };
  d.items = {keys_, Item::words(tr("shortcut-mobile-physical-keyboard-tip"), true)};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}};
  if (!now.empty()) d.buttons.push_back({Button::Plain, "clear", tr("Clear")});
  d.buttons.push_back({Button::Suggested, "ok", tr("OK")});
  d.answer = [id, done = std::move(done)](const std::string &button, const json &v) -> std::string {
    if (button == "clear") return assign(id, json(), ""), done(), "";
    if (button != "ok") return "";
    const json k = parse(text(v, "keys"));
    if (!k.is_object()) return "";
    if (k["mods"].empty()) {
      std::string why = tr("shortcut-must-include-modifiers");
      if (const size_t at = why.find("{}"); at != std::string::npos) why.replace(at, 2, "Ctrl / Alt / Shift");
      return why;
    }
    assign(id, k["mods"], text(k, "key"));
    done();
    return "";
  };
  ui().showDialog(d);
}

std::vector<Section> page(std::function<void()> changed) {
  std::vector<Section> all;
  Section main;
  Row on;
  on.kind = Row::Switch, on.title = tr("Enable keyboard shortcuts in remote session"), on.on = enabled();
  on.subtitle = tr("shortcut-page-description");
  on.toggled = [changed](bool v) { enable(v), changed(); };
  main.rows.push_back(on);
  if (on.on) {
    Row pass;
    pass.kind = Row::Switch, pass.title = tr("Pass-through to remote"), pass.on = passThrough();
    pass.toggled = [changed](bool v) { setPassThrough(v), changed(); };
    main.rows.push_back(pass);
    Row back;
    back.icon = "restart", back.title = tr("Reset to defaults");
    back.run = [changed] { confirm(tr("Reset to defaults"), tr("shortcut-reset-confirm-tip"), [changed] { reset(), changed(); }); };
    main.rows.push_back(back);
  }
  all.push_back(main);
  if (!on.on) return all;
  for (const Group &g : groups()) {
    Section s{tr(g.title) + (g.subtitle ? " · " + tr(g.subtitle) : ""), {}};
    for (const Action &a : g.actions) {
      Row r;
      r.title = tr(a.label), r.value = shown(a.id);
      if (r.value.empty()) r.value = "—";
      r.run = [a, changed] { edit(a, changed); };
      s.rows.push_back(r);
    }
    all.push_back(s);
  }
  return all;
}
}  // namespace core::shortcuts
