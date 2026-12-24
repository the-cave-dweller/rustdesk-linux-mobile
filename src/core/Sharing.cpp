#include "Sharing.h"

#include <glib.h>

#include <algorithm>

#include "Options.h"
#include "Peers.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
constexpr const char *kTemporary = "use-temporary-password", *kPermanent = "use-permanent-password", *kBoth = "use-both-passwords";
}  // namespace

const char *Client::kind() const {
  return files ? "Transfer file" : camera ? "View camera" : terminal ? "Terminal" : !port.empty() ? "TCP tunneling" : "Share screen";
}

Sharing::Sharing() {
  listen("add_connection", [this](const json &e) { addClient(parse(text(e, "client"))); });
  listen("on_client_remove", [this](const json &e) {
    const int id = number(e, "id");
    if (Client *c = client(id)) {
      if (isTrue(e, "close")) {
        clients.erase(clients.begin() + (c - clients.data()));
      } else {
        c->gone = true;
      }
    }
    ui().closeDialog("client-" + std::to_string(id));
    ui().closeDialog("call-" + std::to_string(id));
    updateAwake();
    changed();
    if (!busy()) empty();
  });
  listen("chat_server_mode", [this](const json &e) {
    if (Client *c = client(number(e, "id"))) {
      c->chat->add(false, text(e, "text"));
      ui().bringForward();
      changed();
    }
  });
  listen("update_voice_call_state", [this](const json &e) {
    const json state = parse(text(e, "client"));
    Client *c = client(number(state, "id"));
    if (!c) return;
    c->in_call = isTrue(state, "in_voice_call");
    const bool asks = isTrue(state, "incoming_voice_call");
    if (asks && !c->call_waiting) {
      Dialog d;
      d.tag = "call-" + std::to_string(c->id);
      d.icon = "question";
      d.title = tr("Voice call");
      d.text = c->name + " (" + formatId(c->peer) + ")\n\n" + tr("Do you accept?");
      d.buttons = {{Button::Plain, "no", tr("Dismiss")}, {Button::Suggested, "yes", tr("Accept")}};
      d.answer = [this, id = c->id](const std::string &button, const json &) -> std::string { return answerCall(id, button == "yes"), ""; };
      ui().bringForward();
      ui().showDialog(d);
    }
    c->call_waiting = asks;
    changed();
  });
  id_ = str(call("main_get_my_id"));
  poll();
}

Client *Sharing::client(int id) {
  for (Client &c : clients)
    if (c.id == id) return &c;
  return nullptr;
}

bool Sharing::busy() const {
  return std::any_of(clients.begin(), clients.end(), [](const Client &c) { return !c.gone; });
}

void Sharing::addClient(const json &e) {
  if (!e.is_object()) return;
  const int id = number(e, "id");
  Client *c = client(id);
  if (!c) {
    // A card left from an earlier connection of the same device goes away.
    const std::string peer = text(e, "peer_id");
    std::shared_ptr<Chat> chat;
    for (auto it = clients.begin(); it != clients.end();)
      if (it->gone && it->peer == peer) {
        chat = it->chat, it = clients.erase(it);
      } else {
        ++it;
      }
    clients.push_back({});
    c = &clients.back();
    c->id = id;
    if (chat) c->chat = chat;
  }
  c->accepted = isTrue(e, "authorized");
  c->gone = isTrue(e, "disconnected");
  c->files = isTrue(e, "is_file_transfer"), c->camera = isTrue(e, "is_view_camera"), c->terminal = isTrue(e, "is_terminal");
  c->port = text(e, "port_forward"), c->name = text(e, "name"), c->peer = text(e, "peer_id");
  if (c->accepted) {
    ui().closeDialog("client-" + std::to_string(id));
  } else if (!c->gone) {
    askAccept(*c);
  }
  updateAwake();
  changed();
}

bool Sharing::mayAccept() const { return options::get("approve-mode") != "password"; }

void Sharing::askAccept(const Client &c) {
  Dialog d;
  d.tag = "client-" + std::to_string(c.id);
  d.icon = "question";
  d.title = tr(c.kind());
  d.text = c.name + " (" + formatId(c.peer) + ")\n\n" + tr("Do you accept?") + "\n" + tr("android_new_connection_tip");
  d.buttons = {{Button::Plain, "no", tr("Dismiss")}};
  if (mayAccept()) d.buttons.push_back({Button::Suggested, "yes", tr("Accept")});
  d.locked = true;
  d.answer = [this, id = c.id](const std::string &button, const json &) -> std::string { return accept(id, button == "yes"), ""; };
  ui().bringForward();
  ui().showDialog(d);
}

void Sharing::accept(int id, bool yes) {
  call("cm_login_res", id, yes);
  Client *c = client(id);
  if (!c) return;
  if (yes) {
    c->accepted = true;
  } else {
    clients.erase(clients.begin() + (c - clients.data()));
  }
  ui().closeDialog("client-" + std::to_string(id));
  changed();
  if (!busy()) empty();
}

void Sharing::disconnect(int id) {
  Client *c = client(id);
  if (!c) return;
  if (c->gone) {
    call("cm_remove_disconnected_connection", id);
    clients.erase(clients.begin() + (c - clients.data()));
    changed();
  } else {
    call("cm_close_connection", id);
  }
}

void Sharing::answerCall(int id, bool yes) { call("cm_handle_incoming_voice_call", id, yes); }
void Sharing::endCall(int id) { call("cm_close_voice_call", id); }

void Sharing::say(int id, const std::string &what) {
  if (Client *c = client(id)) {
    call("cm_send_chat", id, what);
    c->chat->add(true, what);
  }
}

void Sharing::updateAwake() { ui().keepAwake(busy() && options::localOn("keep-awake-during-incoming-sessions")); }

void Sharing::setVisible(bool on) {
  if (on == visible_) return;
  visible_ = on;
  if (on) {
    poll();
    timer_.every(500, [this] { poll(); });
  } else {
    timer_.stop();
  }
}

void Sharing::poll() {
  const json state = parse(str(call("main_get_connect_status")));
  const int status = std::clamp(number(state, "status_num"), -1, 1);
  const bool service = options::get("stop-service") != "Y";
  const std::string verify = options::get("verification-method"), approve = options::get("approve-mode");
  std::string password = str(call("main_get_temporary_password"));
  if (!service || verify == kPermanent || approve == "click" || password.empty()) password = "-";
  const std::string length = options::get("temporary-password-length");
  if (!length_.empty() && length != length_) newPassword();
  length_ = length;
  const std::string id = str(call("main_get_my_id"));
  if (status == status_ && service == service_ && password == password_ && id == id_) return;
  status_ = status, service_ = service, password_ = password, id_ = id;
  changed();
}

void Sharing::newPassword() { later([this](const json &) { poll(); }, "main_update_temporary_password"); }

void Sharing::askToggleService() {
  auto turn = [this](bool on) {
    // Asks for the password of the system when the service is installed, so not
    // in the main loop.
    later([this](const json &) { poll(), changed(); }, "main_set_option", "stop-service", on ? "" : "Y");
  };
  if (service_) {
    confirm(tr("Warning"), tr("android_stop_service_tip"), [turn] { turn(false); }, true);
    return;
  }
  if (options::local("show-scam-warning") == "N") return turn(true);
  Dialog d;
  d.tag = "scam";
  d.icon = "warning";
  d.title = tr("scam_title");
  d.text = tr("scam_text1") + "\n\n" + tr("scam_text2");
  d.items = {Item::check("never", tr("Don't show again"), false)};
  d.buttons = {{Button::Suggested, "no", tr("Decline")}, {Button::Plain, "yes", tr("I Agree")}};
  d.counting = "yes", d.seconds = 12, d.wait_buttons = true;
  d.answer = [turn](const std::string &button, const json &v) -> std::string {
    if (button != "yes") return "";
    if (isTrue(v, "never")) options::setLocal("show-scam-warning", "N");
    turn(true);
    return "";
  };
  ui().showDialog(d);
}

std::vector<Permission> Sharing::permissions() const {
  std::vector<Permission> list = {{"enable-keyboard", tr("Input Control")},
                                  {"enable-file-transfer", tr("Transfer file")},
                                  {"enable-audio", tr("Audio Capture")},
                                  {"enable-clipboard", tr("Enable clipboard")},
                                  {"enable-camera", tr("Enable camera")},
                                  {"enable-terminal", tr("Enable terminal")}};
  for (Permission &p : list) p.on = options::on(p.key), p.fixed = options::fixed(p.key);
  return list;
}

void Sharing::setPermission(const std::string &key, bool on) {
  options::turn(key, on);
  // The option is for the next connections; the ones there are told apart.
  const std::string name = key == "enable-keyboard" ? "keyboard" : key == "enable-file-transfer" ? "file"
                         : key == "enable-audio" ? "audio" : key == "enable-clipboard" ? "clipboard" : "";
  if (!name.empty())
    for (const Client &c : clients)
      if (c.accepted && !c.gone) call("cm_switch_permission", c.id, name, on);
  changed();
}

void Sharing::changeId() {
  Dialog d;
  d.tag = "change-id";
  d.title = tr("Change ID");
  d.text = tr("id_change_tip");
  d.items = {Item::entry("id", tr("Your new ID"))};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    const std::string id = text(v, "id");
    if (!g_regex_match_simple("^[A-Za-z][\\w-]{5,15}$", id.c_str(), G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT)) return tr("id_change_tip");
    call("main_change_id", id);
    inThread([this] {
      json status = " ";
      for (int i = 0; i < 300 && status == " "; ++i) g_usleep(100000), status = call("main_get_async_status");
      post([this, why = str(status)] {
        if (why.empty()) {
          ui().closeDialog("change-id");
          ui().toast(tr("Successful"));
          poll();
        } else {
          ui().dialogBusy("change-id", false, tr(why == " " ? "Timeout" : why));
        }
      });
    });
    return kBusy;
  };
  ui().showDialog(d);
}

void Sharing::setPermanentPassword(std::function<void()> then) {
  Dialog d;
  d.tag = "password";
  d.icon = "password";
  d.title = tr("Set permanent password");
  d.items = {Item::password("one", tr("Password")), Item::password("two", tr("Confirmation"))};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  if (str(call("main_get_common", "permanent-password-set")) == "true")
    d.buttons.insert(d.buttons.begin() + 1, {Button::Destructive, "remove", tr("Remove")});
  d.submit = "ok";
  d.answer = [then = std::move(then)](const std::string &button, const json &v) -> std::string {
    if (button == "cancel") return "";
    const std::string one = button == "remove" ? "" : text(v, "one");
    if (button == "ok") {
      if (g_utf8_strlen(one.c_str(), -1) < 6) return tr("Too short, at least 6 characters.");
      if (one != text(v, "two")) return tr("The confirmation is not identical.");
    }
    later([then](const json &done) {
      if (done != true) return ui().dialogBusy("password", false, tr("Failed"));
      ui().closeDialog("password");
      ui().toast(tr("Successful"));
      if (then) then();
    }, "main_set_permanent_password_with_result", one);
    return kBusy;
  };
  ui().showDialog(d);
}

// The three dots of the page.
Menu Sharing::menu() {
  Menu m;
  auto line = [&] { m.push_back({}), m.back().separator = true; };
  auto check = [&](const std::string &label, bool on, bool enabled, std::function<void()> run) {
    m.push_back({label, "", std::move(run)});
    m.back().checkable = true, m.back().checked = on, m.back().enabled = enabled;
  };
  const std::string approve = options::get("approve-mode");
  std::string verify = options::get("verification-method");
  if (verify != kTemporary && verify != kPermanent) verify = kBoth;
  if (options::built("disable-change-id") != "Y") {
    m.push_back({tr("Change ID"), "id", [this] { changeId(); }});
    m.back().enabled = status_ > 0;
    line();
  }
  const bool free = !options::fixed("approve-mode");
  auto setApprove = [this](const char *mode) { return [this, mode] { options::set("approve-mode", mode), poll(), changed(); }; };
  check(tr("Accept sessions via password"), approve == "password", free, setApprove("password"));
  check(tr("Accept sessions via click"), approve == "click", free, setApprove("click"));
  check(tr("Accept sessions via both"), approve != "password" && approve != "click", free, setApprove(""));
  if (approve == "click") return m;
  line();
  if (verify != kTemporary) m.push_back({tr("Set permanent password"), "password", [this] { setPermanentPassword(); }});
  if (verify != kPermanent) {
    m.push_back({tr("One-time password length"), "length", [this] {
      std::string now = options::get("temporary-password-length");
      choose(tr("One-time password length"), now == "8" || now == "10" ? now : "6", {{"6", "6"}, {"8", "8"}, {"10", "10"}},
             [this](const std::string &v) { options::set("temporary-password-length", v), poll(); });
    }});
    check(tr("Numeric one-time password"), options::on("allow-numeric-one-time-password"), !options::fixed("allow-numeric-one-time-password"), [this] {
      options::turn("allow-numeric-one-time-password", !options::on("allow-numeric-one-time-password"));
      newPassword();
    });
  }
  line();
  auto setVerify = [this](const char *method) {
    return [this, method] {
      auto set = [this, method] { options::set("verification-method", method), poll(), changed(); };
      if (std::string(method) == kPermanent && str(call("main_get_common", "permanent-password-set")) != "true")
        return setPermanentPassword(set);
      set();
    };
  };
  check(tr("Use one-time password"), verify == kTemporary, true, setVerify(kTemporary));
  check(tr("Use permanent password"), verify == kPermanent, true, setVerify(kPermanent));
  check(tr("Use both passwords"), verify == kBoth, true, setVerify(kBoth));
  return m;
}
}  // namespace core
