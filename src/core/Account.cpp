#include "Account.h"

#include <glib.h>

#include <set>

#include "App.h"
#include "Http.h"
#include "Options.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
std::string lower(const std::string &s) {
  char *l = g_ascii_strdown(s.c_str(), -1);
  std::string r = l;
  g_free(l);
  return r;
}

// The names and the pictures of the ones that RustDesk knows; the server may
// send others with a picture of its own.
std::string label(const std::string &name) {
  const std::string n = lower(name);
  if (n == "azure") return "Microsoft";
  if (n == "github") return "GitHub";
  if (n == "gitlab") return "GitLab";
  std::string s = name;
  if (!s.empty()) s[0] = g_ascii_toupper(s[0]);
  return s;
}
std::string picture(const std::string &name) {
  const std::string n = lower(name) == "azure" ? "microsoft" : lower(name);
  for (const char *known : {"github", "gitlab", "google", "apple", "facebook", "auth0", "microsoft"})
    if (n == known) return "auth-" + n;
  return "auth-default";
}
}  // namespace

bool Account::in() const { return !options::local("access_token").empty(); }

std::string Account::name() const {
  const json user = parse(options::local("user_info"));
  const std::string shown = text(user, "display_name");
  return shown.empty() ? text(user, "name") : shown;
}

void Account::askLogin() {
  const bool browser_only = options::built("hide-account-password-login") == "Y";
  Dialog d;
  d.tag = "login";
  d.title = tr("Login");
  d.icon = "person";
  if (!browser_only) {
    std::string name = options::local("remember_name");
    if (name.empty()) name = text(parse(options::local("user_info")), "name");
    d.items = {Item::entry("user", tr("Username"), name), Item::password("password", tr("Password"))};
  }
  for (const Provider &p : providers_) d.items.push_back(link(p));
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}};
  if (!browser_only) d.buttons.push_back({Button::Suggested, "ok", tr("Login")}), d.submit = "ok";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    if (text(v, "user").empty()) return tr("Username missed");
    if (text(v, "password").empty()) return tr("Password missed");
    login({{"username", text(v, "user")}, {"password", text(v, "password")}, {"autoLogin", true}, {"type", "account"}}, "login");
    return kBusy;
  };
  ui().showDialog(d);
  if (providers_.empty()) loadProviders();
}

Item Account::link(const Provider &p) {
  Item i;
  i.kind = Item::Link, i.icon = p.icon, i.label = tr("Continue with {" + p.label + "}");
  i.run = [this, p] { enterWith(p); };
  return i;
}

// The ones of the server, below what is already on the screen.
void Account::loadProviders() {
  const std::string server = str(call("main_get_api_server"));
  if (server.empty()) return;
  inThread([this, server] {
    const http::Answer a = http::send({"get", "/api/login-options", json()}, false);
    std::vector<Provider> all;
    auto add = [&](const std::string &name, const std::string &drawing) {
      if (!name.empty()) all.push_back({name, label(name), drawing.empty() ? picture(name) : drawing});
    };
    if (a.error.empty() && a.body.is_array()) {
      for (const auto &o : a.body) {
        const std::string option = str(o);
        if (option.rfind("common-oidc/", 0) != 0) continue;
        const json known = parse(option.substr(12));
        if (known.is_array())
          for (const auto &k : known) add(text(k, "name"), text(k, "icon"));
      }
      if (all.empty())
        for (const auto &o : a.body)
          if (const std::string option = str(o); option.rfind("oidc/", 0) == 0) add(option.substr(5), "");
    }
    post([this, server, all, why = a.error] {
      if (server != str(call("main_get_api_server"))) return;
      if (all.empty()) {
        if (options::built("hide-account-password-login") == "Y") ui().dialogBusy("login", false, why.empty() ? tr("username-login-disabled-oidc-unavailable") : tr(why));
        return;
      }
      std::vector<Item> items;
      for (const Provider &p : all) items.push_back(link(p));
      ui().addItems("login", items);
    });
  });
}

void Account::enterWith(const Provider &p) {
  ui().closeDialog("login");
  shown_url_.clear(), shown_state_.clear();
  askBrowser(p, tr("Waiting account auth"), "");
  const int now = ++attempt_;
  later([this, p, now](const json &) {
    if (now != attempt_) return;
    later([this, p, now](const json &) {
      if (now != attempt_) return;
      waiting_.every(1000, [this, p, now] {
        later([this, p, now](const json &answer) {
          if (now != attempt_) return;
          const json r = parse(str(answer));
          if (!r.is_object()) return;
          const std::string url = text(r, "url"), failed = text(r, "failed_msg");
          std::string state = text(r, "state_msg");
          if (state == "Requesting account auth" && url.empty()) state = "Waiting account auth";
          const json body = r.value("auth_body", json());
          if (body.is_object()) {
            waiting_.stop(), ++attempt_;
            ui().bringForward();
            if (!entered(body, {{"username", text(body.value("user", json::object()), "name")}}, "login-browser")) ui().closeDialog("login-browser"), ui().toast(tr("Failed"));
          } else if (!failed.empty()) {
            stopBrowser();
            ui().closeDialog("login-browser");
            inform(tr("Login"), tr(failed), "error");
          } else if (url != shown_url_ || state != shown_state_) {
            const bool first = shown_url_.empty() && !url.empty();
            askBrowser(p, tr(state), url);
            shown_url_ = url, shown_state_ = state;
            if (first && !isTrue(r, "url_launched")) ui().openLink(url);
          }
        }, "main_account_auth_result");
      });
    }, "main_account_auth", p.name, true);
  }, "main_account_auth_cancel");
}

void Account::askBrowser(const Provider &p, const std::string &state, const std::string &url) {
  Dialog d;
  d.tag = "login-browser";
  d.icon = "wait";
  d.title = p.label;
  d.text = state;
  if (!url.empty()) {
    d.items.push_back(Item::words(tr("Browser didn't open? Use the url below to sign in."), true));
    Item address;
    address.kind = Item::Link, address.icon = "copy", address.label = url, address.short_ = true;
    address.run = [url] { ui().copy(url), ui().toast(tr("Copied")); };
    d.items.push_back(address);
  }
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}};
  d.cancel = "cancel";
  d.locked = true;  // a tap beside it, back from the browser, must not end it
  d.answer = [this](const std::string &, const json &) -> std::string {
    stopBrowser();
    return "";
  };
  ui().showDialog(d);
}

void Account::stopBrowser() {
  waiting_.stop(), ++attempt_;
  later({}, "main_account_auth_cancel");
}

void Account::login(json r, const std::string &tag) {
  r["id"] = call("main_get_my_id");
  r["uuid"] = call("main_get_uuid");
  r["deviceInfo"] = parse(str(call("main_get_login_device_info")));
  inThread([this, r, tag] {
    const http::Answer a = http::send({"post", "/api/login", r}, false);
    post([this, a, r, tag] {
      if (!a.error.empty()) return ui().dialogBusy(tag, false, tr(a.error));
      if (!entered(a.body, r, tag)) ui().dialogBusy(tag, false, tr("Failed"));
    });
  });
}

// What the server says to a login: it is done, or a code is needed.
bool Account::entered(const json &answer, const json &r, const std::string &tag) {
  const std::string type = text(answer, "type");
  if (type == "access_token" && !text(answer, "access_token").empty()) {
    options::setLocal("access_token", text(answer, "access_token"));
    options::setLocal("user_info", answer.value("user", json::object()).dump());
    options::setLocal("remember_name", text(r, "username"));
    ui().closeDialog(tag);
    ui().toast(tr("Successful"));
    app().books.pull();
    pull();
    changed();
    return true;
  }
  if (type != "email_check" && type != "tfa_check") return false;
  ui().closeDialog(tag);
  verify(r, answer);
  return true;
}

void Account::verify(json r, const json &answer) {
  const bool app_code = text(answer, "tfa_type") == "tfa_check" || text(answer, "type") == "tfa_check";
  Dialog d;
  d.tag = "login-code";
  d.icon = "password";
  d.title = tr("Verification code");
  d.text = app_code ? "" : tr("verification_tip");
  Item code = Item::entry("code", tr("Verification code"));
  code.digits = true;
  d.items = {code};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("Verify")}};
  d.submit = "ok";
  d.answer = [this, r, app_code, secret = text(answer, "secret")](const std::string &button, const json &v) mutable -> std::string {
    if (button != "ok") return "";
    r["type"] = "email_code";
    r[app_code ? "tfaCode" : "verificationCode"] = text(v, "code");
    if (!secret.empty()) r["secret"] = secret;
    login(r, "login-code");
    return kBusy;
  };
  ui().showDialog(d);
}

void Account::askLogout() {
  confirm(tr("Logout"), tr("logout_tip"), [this] {
    const json body = {{"id", call("main_get_my_id")}, {"uuid", call("main_get_uuid")}};
    // The token has to be there until the request took it.
    inThread([this, body] {
      http::send({"post", "/api/logout", body});
      post([this] { leave(); });
    });
  });
}

void Account::leave() {
  options::setLocal("access_token", "");
  options::setLocal("user_info", "");
  app().peers.lists_[Peers::Accessible].clear();
  app().books.clear();
  changed();
}

void Account::pull() {
  if (!in() || loading) return;
  loading = true;
  error.clear();
  app().peers.changed();
  inThread([this] {
    json shared;
    const http::Answer a = http::pages("get", "/api/peers?accessible=&status=1", shared);
    post([this, shared, a] {
      loading = false;
      if (a.status == 401) return leave();
      error = a.error;
      auto &others = app().peers.lists_[Peers::Accessible];
      std::set<std::string> online;
      for (const Device &d : others)
        if (d.online) online.insert(d.id);
      others.clear();
      for (const auto &p : shared) {
        Device d;
        const json info = p.value("info", json::object());
        d.id = text(p, "id"), d.user = text(info, "username"), d.host = text(info, "device_name");
        const std::string os = lower(text(info, "os"));  // "windows / Windows 11 Pro"
        d.platform = os.rfind("windows", 0) == 0 ? "Windows" : os.rfind("macos", 0) == 0 ? "Mac OS" : os.rfind("android", 0) == 0 ? "Android"
                   : os.find("linux") != std::string::npos ? "Linux" : "";
        d.login = text(p, "user_name"), d.group = text(p, "device_group_name"), d.note = text(p, "note");
        d.online = online.count(d.id) > 0;
        if (!d.id.empty()) others.push_back(d);
      }
      app().peers.changed();
      app().peers.askOnline();
    });
  });
}
}  // namespace core
