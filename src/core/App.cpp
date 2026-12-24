#include "App.h"

#include <gio/gio.h>

#include <algorithm>

#include "Options.h"

namespace core {
namespace {
App *the_app = nullptr;
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }

// Upstream reads the custom client, starts the runtime of its tasks and tells
// it about the device; the same calls as native_model.dart, in its order.
bool prepare(Ui &ui, bool manager) {
  setUi(&ui);
  startEvents(true);
  if (!manager) call("main_start_dbus_server");
  // The page "Share screen" is the connection manager too, as on a phone.
  call("cm_init");
  gchar *machine = nullptr;
  g_file_get_contents("/etc/machine-id", &machine, nullptr, nullptr);
  call("main_device_id", std::string(machine ? g_strstrip(machine) : ""));
  g_free(machine);
  call("main_device_name", std::string(g_get_host_name()));
  call("main_set_home_dir", std::string(g_get_home_dir()));
  call("main_init", "", "");
  // On a phone the whole screen of the other side is seen at first, which is
  // the default that the core has only on Android.
  if (options::local("mobile-defaults").empty()) {
    options::setPreset("view_style", "adaptive");
    options::setLocal("mobile-defaults", "Y");
  }
  call("main_check_connect_status");
  if (!manager) call("main_check_hwcodec");
  return manager;
}
}  // namespace

App &app() { return *the_app; }
const char *App::version() { return RUSTDESK_MOBILE_VERSION; }

App::App(Ui &ui, bool manager) : manager((the_app = this, prepare(ui, manager))) {
  listen("on_url_scheme_received", [this](const json &e) {
    core::ui().bringForward();
    openLink(text(e, "url"));
  });
  listen("android_needs_deploy", [this](const json &) { settings.askDeploy(true); });
  listen("theme", [](const json &) { core::ui().applyTheme(Settings::theme()); });
  listen("language", [](const json &) { forgetTexts(), core::ui().languageChanged(); });
  ui.applyTheme(Settings::theme());
}

std::string App::lastId() const { return str(call("main_get_last_remote_id")); }

void App::connect(const std::string &id, Kind kind) {
  Target t;
  t.id = id, t.kind = kind;
  connect(t);
}

void App::connect(Target t) {
  const std::string written = plainId(t.id);
  if (written.empty()) return;
  // "id/r" asks for the relay.
  t.id = str(call("main_handle_relay_id", written));
  if (t.id.empty()) return;
  if (t.id != written) t.relay = true;
  auto s = std::make_shared<Session>(t);
  sessions.push_back(s);
  ui().openSession(s);
  if (options::localOn("keep-awake-during-outgoing-sessions")) ui().keepAwake(true);
  s->start();
}

void App::forget(Session *session) {
  sessions.erase(std::remove_if(sessions.begin(), sessions.end(), [&](auto &s) { return s.get() == session; }), sessions.end());
  if (sessions.empty()) ui().keepAwake(sharing.busy() && options::localOn("keep-awake-during-incoming-sessions"));
  later({}, "main_load_recent_peers");
}

bool App::openLink(const std::string &address) {
  GUri *uri = g_uri_parse(address.c_str(), G_URI_FLAGS_NON_DNS, nullptr);
  if (!uri) return false;
  const std::string scheme = str(call("main_uri_prefix_sync"));
  const std::string host = g_uri_get_host(uri) ? g_uri_get_host(uri) : "", path = g_uri_get_path(uri);
  Target t;
  bool good = std::string(g_uri_get_scheme(uri)) + "://" == scheme;
  if (host == "connection" && path.rfind("/new/", 0) == 0) {
    t.id = path.substr(5);
  } else if (host == "connect" || host == "play" || host == "file-transfer" || host == "view-camera" || host == "terminal" || host == "terminal-admin") {
    t.id = path.size() > 1 ? path.substr(1) : "";
    t.kind = host == "file-transfer" ? Kind::Files : host == "view-camera" ? Kind::Camera
           : host.rfind("terminal", 0) == 0 ? Kind::Terminal : Kind::Desktop;
    t.admin = host == "terminal-admin";
  } else if (host == "config" || host == "password") {
    // A link must not be able to change the server or the password.
    good = false;
  } else {
    t.id = host + (path.rfind("/r", 0) == 0 ? path : "");
  }
  if (const char *q = g_uri_get_query(uri)) {
    GHashTable *all = g_uri_parse_params(q, -1, "&", G_URI_PARAMS_CASE_INSENSITIVE, nullptr);
    if (all) {
      auto get = [&](const char *key) {
        const char *v = static_cast<const char *>(g_hash_table_lookup(all, key));
        return std::string(v ? v : "");
      };
      t.ask = get("request-approval") == "true";
      if (!t.ask) t.password = get("password");
      t.relay = g_hash_table_contains(all, "relay");
      if (const std::string key = get("key"); !key.empty() && !t.id.empty()) t.id += "?key=" + key;
      g_hash_table_unref(all);
    }
  }
  g_uri_unref(uri);
  if (!good || t.id.empty()) return false;
  connect(t);
  return true;
}

bool App::scanned(const std::string &what) {
  if (what.rfind(str(call("main_uri_prefix_sync")), 0) == 0) return openLink(what);
  if (what.rfind("config=", 0) != 0) return false;
  return settings.askServer(what.substr(7));
}

void App::openArguments(const std::vector<std::string> &a) {
  Target t;
  for (size_t i = 0; i < a.size(); ++i) {
    const std::string next = i + 1 < a.size() ? a[i + 1] : "";
    if (a[i] == "--connect" || a[i] == "--play") {
      t.id = next, ++i;
    } else if (a[i] == "--file-transfer") {
      t.id = next, t.kind = Kind::Files, ++i;
    } else if (a[i] == "--view-camera") {
      t.id = next, t.kind = Kind::Camera, ++i;
    } else if (a[i] == "--terminal" || a[i] == "--terminal-admin") {
      t.admin = a[i] == "--terminal-admin";
      t.id = next, t.kind = Kind::Terminal, ++i;
    } else if (a[i] == "--password") {
      t.password = next, ++i;
    } else if (a[i] == "--relay") {
      t.relay = true;
    } else if (a[i].find("://") != std::string::npos) {
      openLink(a[i]);
    }
  }
  if (!t.id.empty()) connect(t);
}

void App::quit() {
  const auto all = sessions;
  for (const auto &s : all) s->close();
  if (manager)
    for (const Client &c : sharing.clients)
      if (!c.gone) call("cm_close_connection", c.id);
}
}  // namespace core
