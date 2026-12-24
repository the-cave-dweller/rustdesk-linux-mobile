#include "Settings.h"

#include <gio/gio.h>

#include "App.h"
#include "Options.h"
#include "Shortcuts.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

struct Server {
  std::string id, relay, api, key;
};

// The text other copies of RustDesk make when they export their server: JSON,
// or the same in base64 written backwards.
bool readServer(const std::string &shared, Server &s) {
  const std::string t = trim(shared);
  json j = parse(t);
  if (!j.is_object()) {
    std::string b(t.rbegin(), t.rend());
    for (char &c : b) c = c == '-' ? '+' : c == '_' ? '/' : c;
    while (b.size() % 4) b += '=';
    gsize n = 0;
    guchar *raw = g_base64_decode(b.c_str(), &n);
    j = parse(std::string(reinterpret_cast<char *>(raw), n));
    g_free(raw);
  }
  if (!j.is_object() || !j.contains("host")) return false;
  s = {text(j, "host"), text(j, "relay"), text(j, "api"), text(j, "key")};
  return true;
}

std::string writeServer(const Server &s) {
  const std::string j = json{{"host", s.id}, {"relay", s.relay}, {"api", s.api}, {"key", s.key}}.dump();
  char *b = g_base64_encode(reinterpret_cast<const guchar *>(j.data()), j.size());
  std::string t(b);
  g_free(b);
  for (char &c : t) c = c == '+' ? '-' : c == '/' ? '_' : c;
  return {t.rbegin(), t.rend()};
}

std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> list;
  std::string word;
  for (char c : s + "\n") {
    if (c == ',' || c == ';' || g_ascii_isspace(c)) {
      if (!word.empty()) list.push_back(word), word.clear();
    } else {
      word += c;
    }
  }
  return list;
}

bool isAddress(const std::string &s) {
  GInetAddressMask *m = g_inet_address_mask_new_from_string(s.c_str(), nullptr);
  if (!m) return false;
  g_object_unref(m);
  return true;
}

Row action(const char *icon, const std::string &title, std::function<void()> run, const std::string &value = "") {
  Row r;
  r.icon = icon, r.title = title, r.value = value, r.run = std::move(run);
  return r;
}
}  // namespace

std::string Settings::title(const std::string &name) {
  return tr(name == "display" ? "Display Settings" : name == "shortcuts" ? "Keyboard shortcuts" : "Settings");
}

std::string Settings::theme() {
  const std::string t = options::local("theme");
  return t == "dark" || t == "light" ? t : "";
}

std::vector<Section> Settings::page(const std::string &name) {
  if (name == "shortcuts") return shortcuts::page([this] { changed(); });
  return name == "display" ? displayPage() : mainPage();
}

Row Settings::option(const std::string &key, const std::string &title, bool local, bool inverted) {
  Row r;
  r.kind = Row::Switch;
  r.title = title;
  r.on = (local ? options::localOn(key) : options::on(key)) != inverted;
  r.enabled = !options::fixed(key);
  r.toggled = [this, key, local, inverted](bool on) {
    if (local) {
      options::turnLocal(key, on != inverted);
    } else {
      options::turn(key, on != inverted);
    }
    changed();
  };
  return r;
}

bool Settings::hasServer() {
  return call("is_disable_settings") != true && options::built("hide-network-settings") != "Y" && options::built("hide-server-settings") != "Y";
}

std::vector<Section> Settings::mainPage() {
  std::vector<Section> all;
  Account &account = app().account;
  const bool share = call("is_outgoing_only") != true, connects = call("is_incoming_only") != true;
  const bool locked = call("is_disable_settings") == true;
  const bool security = share && !locked && options::built("hide-security-settings") != "Y";
  const bool network = options::built("hide-network-settings") != "Y";

  if (call("is_disable_account") != true) {
    Section s{tr("Account"), {}};
    if (account.in()) {
      s.rows.push_back(action("person", tr("Logout") + " (" + account.name() + ")", [&account] { account.askLogout(); }));
    } else {
      s.rows.push_back(action("person", tr("Login"), [&account] { account.askLogin(); }));
    }
    all.push_back(s);
  }

  Section main{tr("Settings"), {}};
  if (hasServer()) {
    const std::string now = options::get("custom-rendezvous-server");
    main.rows.push_back(action("cloud", tr("ID/Relay Server"), [this] { askServer(); }, now));
  }
  if (network && options::built("hide-proxy-settings") != "Y")
    main.rows.push_back(action("proxy", tr("Socks5/Http(s) Proxy"), [this] { askProxy(); }));
  if (share) main.rows.push_back(action("cloud_up", tr("Deploy"), [this] { askDeploy(); }));
  if (!locked && network) {
    if (options::built("hide-websocket-settings") != "Y") main.rows.push_back(option("allow-websocket", tr("Use WebSocket")));
    main.rows.push_back(option("allow-insecure-tls-fallback", tr("Allow insecure TLS fallback")));
    main.rows.push_back(option("disable-udp", tr("Disable UDP")));
    main.rows.back().on = options::get("disable-udp") == "Y";
  }
  if (connects) {
    main.rows.push_back(option("enable-udp-punch", tr("Enable UDP hole punching"), true));
    main.rows.push_back(option("enable-ipv6-punch", tr("Enable IPv6 P2P connection"), true));
    main.rows.push_back(option("enable-webrtc", tr("Enable WebRTC P2P connection"), true));
  }
  main.rows.push_back(action("language", tr("Language"), [this] { askLanguage(); }));
  main.rows.push_back(action("theme", tr("Theme"), [this] {
    choose(tr("Theme"), theme(), {{"light", tr("Light")}, {"dark", tr("Dark")}, {"", tr("Follow System")}}, [this](const std::string &v) {
      options::setLocal("theme", v);
      ui().applyTheme(v);
      later({}, "main_change_theme", v);
      changed();
    });
  }, tr(theme() == "dark" ? "Dark" : theme() == "light" ? "Light" : "Follow System")));
  if (connects) main.rows.push_back(option("keep-awake-during-outgoing-sessions", tr("keep-awake-during-outgoing-sessions-label"), true));
  if (share) main.rows.push_back(option("keep-awake-during-incoming-sessions", tr("keep-awake-during-incoming-sessions-label"), true));
  main.rows.push_back(option("enable-show-terminal-extra-keys", tr("Show terminal extra keys"), true));
  all.push_back(main);

  if (call("main_has_hwcodec") == true)
    all.push_back({tr("Hardware Codec"), {option("enable-hwcodec", tr("Enable hardware codec"))}});

  Section recording{tr("Recording"), {}};
  if (share) recording.rows.push_back(option("allow-auto-record-incoming", tr("Automatically record incoming sessions")));
  if (connects) recording.rows.push_back(option("allow-auto-record-outgoing", tr("Automatically record outgoing sessions"), true));
  Row folder;
  folder.kind = Row::Info;
  folder.title = tr("Directory");
  folder.subtitle = str(call("main_video_save_directory", false));
  recording.rows.push_back(folder);
  all.push_back(recording);

  if (security) {
    Section tfa{"2FA", {}};
    const bool has = call("main_has_valid_2fa_sync") == true;
    Row r;
    r.kind = Row::Switch, r.title = tr("enable-2fa-title"), r.on = has;
    r.toggled = [this](bool) { ask2fa(); };
    tfa.rows.push_back(r);
    if (has) {
      r.title = tr("Telegram bot"), r.on = call("main_has_valid_bot_sync") == true;
      r.toggled = [this](bool) { askBot(); };
      tfa.rows.push_back(r);
      Row trust = option("enable-trusted-devices", tr("Enable trusted devices"));
      trust.subtitle = tr("enable-trusted-devices-tip");
      tfa.rows.push_back(trust);
      if (trust.on) tfa.rows.push_back(action("devices", tr("Manage trusted devices"), [this] { askTrusted(); }));
    }
    all.push_back(tfa);

    Section s{tr("Share screen"), {}};
    s.rows.push_back(option("enable-lan-discovery", tr("Deny LAN discovery"), false, true));
    auto list = [&](const char *key, const char *label, std::function<void()> ask) {
      const std::string now = options::get(key);
      Row w;
      w.kind = Row::Switch, w.title = tr(label), w.on = w.warning = !now.empty() && now != ",";
      w.enabled = !options::fixed(key);
      w.toggled = [ask = std::move(ask)](bool) { ask(); };
      s.rows.push_back(w);
    };
    list("whitelist", "Use IP Whitelisting", [this] { askList("whitelist", tr("IP Whitelisting"), tr("whitelist_cidr_tip"), true); });
    list("id-whitelist", "Use ID whitelisting", [this] {
      askList("id-whitelist", tr("ID whitelisting"), tr("id_whitelist_wildcard_tip") + "\n" + tr("id_whitelist_caveat_tip"), false);
    });
    s.rows.push_back(option("enable-abr", tr("Adaptive bitrate")));
    s.rows.push_back(option("enable-record-session", tr("Enable recording session")));
    Row direct = option("direct-server", tr("Direct IP Access"));
    if (direct.on) {
      const std::string port = options::get("direct-access-port");
      direct.subtitle = tr("Local Address") + ": " + options::get("local-ip-addr") + (port.empty() ? "" : ":" + port);
      direct.edit = [this] { askNumber("direct-access-port", tr("Change Local Port"), "21118"); };
    }
    s.rows.push_back(direct);
    Row leave = option("allow-auto-disconnect", tr("auto_disconnect_option_tip"));
    if (leave.on) {
      const std::string minutes = options::get("auto-disconnect-timeout");
      leave.subtitle = (minutes.empty() ? "10" : minutes) + " min";
      leave.edit = [this] { askNumber("auto-disconnect-timeout", tr("Timeout in minutes"), "10"); };
    }
    s.rows.push_back(leave);
    all.push_back(s);
  }

  if (connects) {
    Row r = action("display", tr("Display Settings"), [] { ui().openSettings("display"); });
    r.arrow = true;
    Row k = action("keyboard", tr("Keyboard shortcuts"), [] { ui().openSettings("shortcuts"); });
    k.arrow = true;
    all.push_back({tr("Display Settings"), {r, k}});
  }

  Section about{tr("About"), {}};
  auto shown = [](const std::string &v) { return [v] { ui().copy(v), ui().toast(tr("Copied")); }; };
  const std::string fingerprint = str(call("main_get_fingerprint")), id = str(call("main_get_my_id"));
  about.rows.push_back(action("info", tr("Version") + ": " + str(call("main_get_version")), [] { ui().openLink("https://rustdesk.com/"); },
                              std::string("Mobile ") + App::version()));
  about.rows.push_back(action("clock", tr("Build Date"), {}, str(call("main_get_build_date"))));
  about.rows.back().kind = Row::Info;
  if (!fingerprint.empty()) about.rows.push_back(action("fingerprint", tr("Fingerprint"), shown(fingerprint), fingerprint));
  about.rows.push_back(action("id", tr("ID"), shown(id), id));
  about.rows.push_back(action("privacy", tr("Privacy Statement"), [] { ui().openLink("https://rustdesk.com/privacy.html"); }));
  all.push_back(about);
  return all;
}

std::vector<Section> Settings::displayPage() {
  auto pick = [this](const std::string &title, const std::string &key, const std::vector<Choice> &choices) {
    const std::string now = options::preset(key);
    std::string label;
    for (const Choice &c : choices)
      if (c.value == now) label = c.label;
    return action("", title, [this, title, key, choices, now] {
      choose(title, now, choices, [this, key](const std::string &v) { options::setPreset(key, v), changed(); });
    }, label);
  };
  Section first;
  first.rows.push_back(pick(tr("Default View Style"), "view_style", {{"original", tr("Scale original")}, {"adaptive", tr("Scale adaptive")}}));
  first.rows.push_back(pick(tr("Default Image Quality"), "image_quality",
                            {{"best", tr("Good image quality")}, {"balanced", tr("Balanced")}, {"low", tr("Optimize reaction time")}}));
  std::vector<Choice> codecs = {{"auto", tr("Auto")}, {"vp8", "VP8"}, {"vp9", "VP9"}, {"av1", "AV1"}};
  const json hard = parse(str(call("main_supported_hwdecodings")));
  if (isTrue(hard, "h264")) codecs.push_back({"h264", "H264"});
  if (isTrue(hard, "h265")) codecs.push_back({"h265", "H265"});
  first.rows.push_back(pick(tr("Default Codec"), "codec-preference", codecs));

  Section others{tr("Other Default Options"), {}};
  for (const auto &[label, key] : std::vector<std::pair<const char *, const char *>>{
           {"View Mode", "view_only"}, {"Show remote cursor", "show_remote_cursor"}, {"Follow remote cursor", "follow_remote_cursor"},
           {"Follow remote window focus", "follow_remote_window"}, {"Show quality monitor", "show_quality_monitor"}, {"Mute", "disable_audio"},
           {"Disable clipboard", "disable_clipboard"}, {"Lock after session end", "lock_after_session_end"}, {"Privacy mode", "privacy_mode"},
           {"True color (4:4:4)", "i444"}, {"Reverse mouse wheel", "reverse_mouse_wheel"}, {"swap-left-right-mouse", "swap-left-right-mouse"},
           {"Keep terminal sessions on disconnect", "terminal-persistent"}}) {
    Row r;
    r.kind = Row::Switch, r.title = tr(label), r.on = options::preset(key) == "Y", r.enabled = !options::fixed(key);
    r.toggled = [this, key = std::string(key)](bool on) { options::setPreset(key, on ? "Y" : ""), changed(); };
    others.rows.push_back(r);
  }
  return {first, others};
}

// Dialogs --------------------------------------------------------------------

bool Settings::askServer(const std::string &shared) {
  const Server now{options::get("custom-rendezvous-server"), options::get("relay-server"), options::get("api-server"), options::get("key")};
  Server shown = now;
  if (!shared.empty() && !readServer(shared, shown)) return false;
  Dialog d;
  d.tag = "server";
  d.title = tr("ID/Relay Server");
  d.items = {Item::entry("id", tr("ID Server"), shown.id), Item::entry("relay", tr("Relay Server"), shown.relay),
             Item::entry("api", tr("API Server"), shown.api, "https://"), Item::entry("key", "Key", shown.key)};
  Item scan;
  scan.kind = Item::Link, scan.icon = "qr", scan.label = tr("Scan QR code");
  scan.run = [] { ui().closeDialog("server"), ui().openScanner(); };
  d.items.push_back(scan);
  Item in, out;
  in.kind = out.kind = Item::Link;
  in.icon = "paste", in.label = tr("Import server config");
  in.run = [this] {
    ui().paste([this](const std::string &shared) {
      Server s;
      if (!readServer(shared, s)) return ui().toast(tr("Invalid server configuration"));
      options::set("custom-rendezvous-server", s.id);
      options::set("relay-server", s.relay);
      options::set("api-server", s.api);
      options::set("key", s.key);
      ui().toast(tr("Import server configuration successfully"));
      ui().closeDialog("server");
      askServer();
      changed();
    });
  };
  out.icon = "copy", out.label = tr("Export Server Config");
  out.run = [now] { ui().copy(writeServer(now)), ui().toast(tr("Export server configuration successfully")); };
  d.items.push_back(in);
  if (!now.id.empty()) d.items.push_back(out);
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    auto clean = [&](const char *key) {
      std::string s = trim(text(v, key));
      if (!s.empty() && s.back() == '/') s.pop_back();
      return s;
    };
    const Server s{clean("id"), clean("relay"), clean("api"), trim(text(v, "key"))};
    if (!s.api.empty() && s.api.rfind("http://", 0) != 0 && s.api.rfind("https://", 0) != 0)
      return tr("API Server") + ": " + tr("invalid_http");
    inThread([this, s] {
      std::string why;
      for (const auto &[label, address] : {std::pair{"ID Server", s.id}, {"Relay Server", s.relay}}) {
        if (address.empty() || !why.empty()) continue;
        const std::string error = str(call("main_test_if_valid_server", address, true));
        if (!error.empty()) why = tr(label) + ": " + tr(error);
      }
      post([this, s, why] {
        if (!why.empty()) return ui().dialogBusy("server", false, why);
        options::set("custom-rendezvous-server", s.id);
        options::set("relay-server", s.relay);
        options::set("api-server", s.api);
        options::set("key", s.key);
        ui().closeDialog("server");
        ui().toast(tr("Successful"));
        changed();
      });
    });
    return kBusy;
  };
  ui().showDialog(d);
  return true;
}

void Settings::askDeploy(bool needed) {
  if (needed) return confirm(tr("Deploy"), tr("server_requires_deployment_tip"), [this] { askDeploy(); });
  Dialog d;
  d.tag = "deploy";
  d.icon = "cloud_up";
  d.title = tr("Deploy");
  d.items = {Item::password("token", tr("API Token")), Item::entry("id", tr("Custom ID (optional)"))};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    const std::string token = trim(text(v, "token"));
    if (token.empty()) return tr("token is required!");
    later([this](const json &answer) {
      if (const std::string why = str(answer); !why.empty()) {
        // What the server says may come as it was sent.
        const std::string said = text(json::parse(why, nullptr, false), "error");
        return ui().dialogBusy("deploy", false, tr(said.empty() ? why : said));
      }
      ui().closeDialog("deploy");
      ui().toast(tr("Successful"));
      changed();
    }, "main_deploy_device", token, trim(text(v, "id")));
    return kBusy;
  };
  ui().showDialog(d);
}

void Settings::askProxy() {
  const json now = call("main_get_socks");
  auto at = [&](size_t i) { return now.is_array() && now.size() > i ? str(now[i]) : std::string(); };
  Dialog d;
  d.tag = "proxy";
  d.title = tr("Socks5/Http(s) Proxy");
  d.text = tr("default_proxy_tip");
  Item password = Item::password("password", tr("Password"));
  password.value = at(2);
  d.items = {Item::entry("proxy", tr("Server"), at(0), "socks5://"), Item::entry("user", tr("Username"), at(1)), password};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    const std::string proxy = trim(text(v, "proxy")), user = trim(text(v, "user")), password = text(v, "password");
    inThread([=] {
      const size_t scheme = proxy.find("://");
      const std::string why = proxy.empty() ? "" : str(call("main_test_if_valid_server", scheme == std::string::npos ? proxy : proxy.substr(scheme + 3), false));
      if (why.empty()) call("main_set_socks", proxy, user, password);
      post([why] {
        if (!why.empty()) return ui().dialogBusy("proxy", false, tr(why));
        ui().closeDialog("proxy");
        ui().toast(tr("Successful"));
      });
    });
    return kBusy;
  };
  ui().showDialog(d);
}

void Settings::askList(const std::string &key, const std::string &title, const std::string &hint, bool addresses) {
  const std::string now = options::get(key);
  std::string lines;
  for (const std::string &w : words(now)) lines += (lines.empty() ? "" : "\n") + w;
  Dialog d;
  d.tag = "list";
  d.title = title;
  d.text = tr("whitelist_sep");
  Item list = Item::entry("list", "", lines);
  list.multiline = true;
  d.items = {Item::words(hint, true), list};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Plain, "clear", tr("Clear")}, {Button::Suggested, "ok", tr("OK")}};
  d.cancel = "cancel";
  d.answer = [this, key, addresses](const std::string &button, const json &v) -> std::string {
    if (button != "cancel") {
      std::string joined;
      for (const std::string &w : button == "clear" ? std::vector<std::string>() : words(text(v, "list"))) {
        if (addresses ? !isAddress(w) : !g_regex_match_simple("^[\\w*?@.-]+$", w.c_str(), G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT))
          return tr(addresses ? "Invalid IP" : "Invalid ID") + " " + w;
        joined += (joined.empty() ? "" : ",") + w;
      }
      options::set(key, joined);
    }
    // Also on cancel: the switch that was touched goes back to what is true.
    changed();
    return "";
  };
  ui().showDialog(d);
}

void Settings::askNumber(const std::string &key, const std::string &title, const std::string &hint) {
  Dialog d;
  d.tag = "number";
  d.title = title;
  Item n = Item::entry("value", "", options::get(key), hint);
  n.digits = true;
  d.items = {n};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this, key](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    const std::string n = trim(text(v, "value"));
    if (!n.empty() && (n.find_first_not_of("0123456789") != std::string::npos || n.size() > 5 || std::atoi(n.c_str()) > 65535)) return tr("Invalid value");
    options::set(key, n);
    changed();
    return "";
  };
  ui().showDialog(d);
}

void Settings::ask2fa() {
  if (call("main_has_valid_2fa_sync") == true) {
    confirm(tr("enable-2fa-title"), tr("cancel-2fa-confirm-tip"), [this] { options::set("2fa", ""), changed(); }, true, [this] { changed(); });
    return;
  }
  const std::string link = str(call("main_generate2fa"));
  const size_t at = link.find("secret=");
  const std::string secret = at == std::string::npos ? "" : link.substr(at + 7, link.find('&', at) - at - 7);
  Dialog d;
  d.tag = "2fa";
  d.title = tr("enable-2fa-title");
  d.text = tr("enable-2fa-desc");
  Item qr;
  qr.kind = Item::Code, qr.value = link;
  Item code = Item::entry("code", tr("Verification code"));
  code.digits = true;
  d.items = {qr, Item::words(secret, true), code};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok", d.cancel = "cancel";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button == "ok" && call("main_verify2fa", trim(text(v, "code"))) != true) return tr("wrong-2fa-code");
    changed();
    return "";
  };
  ui().showDialog(d);
}

void Settings::askBot() {
  if (call("main_has_valid_bot_sync") == true) {
    confirm(tr("Telegram bot"), tr("cancel-bot-confirm-tip"), [this] { options::set("bot", ""), changed(); }, true, [this] { changed(); });
    return;
  }
  Dialog d;
  d.tag = "bot";
  d.title = tr("Telegram bot");
  d.text = tr("enable-bot-desc");
  d.items = {Item::entry("token", tr("Token"))};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok", d.cancel = "cancel";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return changed(), "";
    later([this](const json &why) {
      if (!str(why).empty()) return ui().dialogBusy("bot", false, tr(str(why)));
      ui().closeDialog("bot");
      changed();
    }, "main_verify_bot", trim(text(v, "token")));
    return kBusy;
  };
  ui().showDialog(d);
}

void Settings::askTrusted() {
  later([this](const json &answer) {
    const json devices = parse(str(answer));
    Dialog d;
    d.tag = "trusted";
    d.title = tr("Manage trusted devices");
    if (devices.is_array())
      for (const auto &t : devices) d.items.push_back(Item::words(text(t, "name") + " (" + text(t, "id") + ") · " + text(t, "platform")));
    if (d.items.empty()) d.text = tr("Empty");
    d.buttons = {{Button::Plain, "close", tr("Close")}};
    if (!d.items.empty()) d.buttons.push_back({Button::Destructive, "clear", tr("Delete")});
    d.answer = [this](const std::string &button, const json &) -> std::string {
      if (button == "clear") later([this](const json &) { changed(); }, "main_clear_trusted_devices");
      return "";
    };
    ui().showDialog(d);
  }, "main_get_trusted_devices");
}

void Settings::askLanguage() {
  std::vector<Choice> list{{"", tr("Default")}};
  const json languages = parse(str(call("main_get_langs")));
  if (languages.is_array())
    for (const auto &l : languages)
      if (l.is_array() && l.size() > 1) list.push_back({str(l[0]), str(l[1])});
  choose(tr("Language"), options::local("lang"), list, [](const std::string &v) {
    options::setLocal("lang", v);
    later({}, "main_change_language", v);
    forgetTexts();
    ui().languageChanged();
  });
}
}  // namespace core
