#include "Session.h"

#include <glib.h>

#include <cmath>

#include "Files.h"
#include "Options.h"
#include "Terminal.h"
#include "rustdesk_core.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }

// RustDesk 1.5.5 reports this before it opens the relay. The optional
// suffix is added by Client::start. Match before translating the event.
bool rendezvousReopenFailed(const std::string &body) {
  constexpr auto reason = "Failed to connect via relay server: Failed to connect to rendezvous server";
  return body == reason || body == std::string(reason) + ": Please try later";
}

// Some messages are two texts put together: "Failed ...: reason", "x_tip rest".
std::string translated(const std::string &message) {
  if (message.rfind("Failed", 0) == 0 && message.find(": ") != std::string::npos) {
    const size_t at = message.find(": ");
    return tr(message.substr(0, at)) + ": " + tr(message.substr(at + 2));
  }
  const size_t space = message.find(' ');
  if (space != std::string::npos && space > 4 && message.compare(space - 4, 4, "_tip") == 0)
    return tr(message.substr(0, space)) + " " + tr(message.substr(space + 1));
  return tr(message);
}

Display displayOf(const json &e) {
  Display d;
  d.x = number(e, "x");
  d.y = number(e, "y");
  d.width = number(e, "width", 1280);
  d.height = number(e, "height", 720);
  d.original_width = number(e, "original_width", -1);
  d.original_height = number(e, "original_height", -1);
  d.cursor_embedded = number(e, "cursor_embedded") == 1;
  const int scaled = number(e, "scaled_width");
  if (scaled > 0 && d.width > 0) d.scale = std::max(1.0, double(d.width) / scaled);
  return d;
}
}  // namespace

Session::Session(const core::Target &target) : gestures(*this), mouse(*this), target_(target) {
  char *uuid = g_uuid_string_random();
  uuid_ = uuid;
  g_free(uuid);
  canvas.send_move = [this](double x, double y) {
    if (mayControl()) sendMouse({{"x", std::to_string(int(x))}, {"y", std::to_string(int(y))}});
  };
  canvas.changed = [this] {
    if (view_) view_->canvasChanged();
  };
  mouse.changed = canvas.changed;
}

Session::~Session() { close(); }

void Session::start() {
  if (started_) return;
  started_ = true;
  if (target_.kind == Kind::Files) files = std::make_shared<Files>(*this);
  if (target_.kind == Kind::Terminal) terminal = std::make_shared<Terminal>(*this);
  if (target_.kind == Kind::Terminal && target_.admin) call("main_set_env", "IS_TERMINAL_ADMIN", "Y");
  waitDialog(tr("Connecting..."), "");
  const std::string made = str(call("session_add_sync", uuid_, target_.id, target_.kind == Kind::Files,
                                    target_.kind == Kind::Camera, false, false, target_.kind == Kind::Terminal, "",
                                    target_.relay, target_.password, target_.shared, nullptr,
                                    target_.ask ? "request-approval" : ""));
  if (!made.empty()) {
    message("error", "Connection Error", made, "", false);
    return;
  }
  // The events of a session come from threads of the core, for as long as the
  // core has the session. This keeps a way back to it that outlives it.
  auto *back = new std::weak_ptr<Session>(shared_from_this());
  char *error = rd_session_start(
      uuid_.c_str(), target_.id.c_str(),
      [](void *owner, const rd_session_event *event) {
        const auto &back = *static_cast<std::weak_ptr<Session> *>(owner);
        if (event->kind == RD_FRAME) {
          post([back, display = event->display] {
            if (auto s = back.lock()) s->onFrame(display);
          });
        } else if (event->kind == RD_CURSOR) {
          auto shape = std::make_shared<Shape>();
          shape->width = event->width, shape->height = event->height;
          shape->hot_x = event->hot_x, shape->hot_y = event->hot_y;
          shape->rgba.assign(event->pixels, event->pixels + event->pixels_len);
          post([back, shape, id = std::string(event->text)] {
            auto s = back.lock();
            if (!s || shape->rgba.size() < size_t(shape->width) * shape->height * 4) return;
            if (s->shapes_.size() > 200) s->shapes_.clear();
            s->shapes_[id] = std::move(*shape);
            if (id == s->shape_id_ && s->view_) s->view_->pointerChanged();
          });
        } else {
          auto e = std::make_shared<json>(parse(event->text));
          if (!e->is_object()) return;
          post([back, e] {
            if (auto s = back.lock()) s->onEvent(*e);
          });
        }
      },
      back);
  if (error) {
    const std::string text = error;
    rd_free(error);
    message("error", "Connection Error", text, "", false);
  }
}

void Session::close() {
  if (over_) return;
  over_ = true;
  gestures.cancel();
  if (started_) {
    if (voice != Voice::None) core::later({}, "session_close_voice_call", uuid_);
    core::later({}, "session_close", uuid_);
    for (const char *of : {"", "-display", "-typing"}) ui().closeDialog(uuid_ + of);
  }
  if (files) files->close();
  if (view_) view_->closed();
}

void Session::askClose() {
  Dialog d;
  d.tag = uuid_;
  d.icon = "question";
  d.title = tr("Close");
  d.text = tr("Are you sure to close the connection?");
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Destructive, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this](const std::string &button, const json &) -> std::string {
    if (button == "ok") close();
    return "";
  };
  present(d);
}

// A dialog or a menu may still be on the screen when the session is over.
void Session::present(Dialog d) {
  d.owner = shared_from_this();
  ui().showDialog(d);
}

Menu Session::held(Menu m) {
  for (MenuItem &i : m)
    if (i.run)
      i.run = [self = shared_from_this(), run = std::move(i.run)] {
        if (!self->over_) run();
      };
  return m;
}

void Session::notify() {
  if (view_) view_->changed();
}

std::string Session::title() const {
  const json config = parse(str(core::call("main_get_peer_sync", target_.id)));
  const std::string alias = str(core::call("main_get_peer_option_sync", target_.id, "alias"));
  if (!alias.empty()) return alias;
  if (!peer_.host.empty()) return peer_.user.empty() ? peer_.host : peer_.user + "@" + peer_.host;
  return target_.id;
}

bool Session::allowed(const std::string &permission) const {
  auto found = permissions_.find(permission);
  return found == permissions_.end() || found->second;
}

bool Session::pointerHidden() const {
  if (peer_.android() || target_.kind == Kind::Camera) return true;
  return peer_.current < int(peer_.displays.size()) && peer_.displays[peer_.current].cursor_embedded;
}

std::string Session::security() const {
  if (!peer_.known) return "";
  const std::string how = direct_ ? (secure_ ? "Direct and encrypted connection" : "Direct and unencrypted connection")
                                  : (secure_ ? "Relayed and encrypted connection" : "Relayed and unencrypted connection");
  return tr(how) + (stream_.empty() ? "" : " (" + stream_ + ")");
}

// Events ---------------------------------------------------------------------

void Session::onFrame(size_t display) {
  rd_frame f = rd_frame_take(uuid_.c_str(), display);
  if (!f.token) return;
  std::unique_ptr<void, decltype(&rd_frame_release)> owner(f.token, rd_frame_release);
  if (over_ || display >= peer_.displays.size() || int(display) != peer_.current) return;
  const Display &d = peer_.displays[display];
  // Reject stale pictures even when rotation leaves the byte count unchanged.
  if (d.width <= 0 || d.height <= 0 || f.width != size_t(d.width) ||
      f.height != size_t(d.height) || f.width > SIZE_MAX / 4 / f.height) return;
  if (f.gst_buffer) {
    if (f.pixels || f.len || f.divisor != 1 || !view_) return;
    std::shared_ptr<void> token(owner.release(), rd_frame_release);
    if (!view_->nativeFrame({token, f.gst_buffer}, d.width, d.height)) return;
  } else {
    if (!f.pixels || (f.divisor != 1 && f.divisor != 2 && f.divisor != 4) ||
        f.width % f.divisor || f.height % f.divisor) return;
    size_t w = f.width / f.divisor, h = f.height / f.divisor;
    if (f.len != w * h * 4) return;
    if (view_) {
      GBytes *bytes = g_bytes_new_with_free_func(f.pixels, f.len, rd_frame_release, owner.release());
      view_->frame(bytes, int(w), int(h));
      g_bytes_unref(bytes);
    }
  }
  if (waiting_) {
    waiting_ = false;
    ui().closeDialog(uuid_);
    recording_ = ask("session_get_is_recording") == true;
    notify();
  }
}

void Session::onEvent(const json &e) {
  if (over_) return;
  const std::string name = text(e, "name");
  if (files && files->onEvent(name, e)) return;
  if (name == "msgbox") {
    onMessage(e);
  } else if (name == "cancel_msgbox") {
    ui().closeDialog(uuid_);
  } else if (name == "peer_info") {
    onPeer(e);
  } else if (name == "sync_peer_info") {
    const json displays = parse(text(e, "displays"));
    if (!displays.is_array() || displays.empty()) return;
    peer_.displays.clear();
    for (const auto &d : displays) peer_.displays.push_back(displayOf(d));
    if (peer_.current >= int(peer_.displays.size())) peer_.current = 0;
    showDisplay();
    notify();
  } else if (name == "sync_platform_additions") {
    const json more = parse(text(e, "platform_additions"));
    // The virtual displays are told each time that there is any.
    for (const char *key : {"rustdesk_virtual_displays", "amyuni_virtual_displays"}) peer_.additions.erase(key);
    if (more.is_object()) peer_.additions.update(more);
    notify();
  } else if (name == "connection_ready") {
    transport_ready_ = true;
    secure_ = isTrue(e, "secure"), direct_ = isTrue(e, "direct"), stream_ = text(e, "stream_type");
  } else if (name == "switch_display") {
    onDisplay(e);
  } else if (name == "follow_current_display") {
    const int d = number(e, "display_idx");
    if (d >= 0 && d < int(peer_.displays.size())) peer_.current = d, showDisplay(), notify();
  } else if (name == "cursor_id") {
    shape_id_ = text(e, "id");
    if (view_) view_->pointerChanged();
  } else if (name == "cursor_position") {
    canvas.remoteMoved(number(e, "x"), number(e, "y"));
  } else if (name == "clipboard") {
    ui().copy(text(e, "content"));
  } else if (name == "permission") {
    for (const auto &[key, value] : e.items())
      if (key != "name") permissions_[key] = isTrue(e, key.c_str());
    notify();
  } else if (name == "chat_client_mode") {
    chat.add(false, text(e, "text"));
    notify();
  } else if (name == "toast") {
    ui().toast(tr(text(e, "text")));
  } else if (name == "update_quality_status") {
    for (auto [key, to] : {std::pair{"speed", &quality_.speed}, {"delay", &quality_.delay}, {"target_bitrate", &quality_.bitrate},
                           {"codec_format", &quality_.codec}, {"chroma", &quality_.chroma}})
      if (const std::string v = text(e, key); !v.empty()) *to = v;
    const json fps = parse(text(e, "fps"));
    if (const std::string v = text(fps, std::to_string(peer_.current).c_str()); !v.empty()) quality_.fps = v;
    if (shows_quality_) notify();
  } else if (name == "update_block_input_state") {
    blocked_input_ = text(e, "input_state") == "on";
    notify();
  } else if (name == "update_privacy_mode") {
    privacy_ = toggled("privacy-mode") ? option("privacy-mode-impl-key") : "";
    if (toggled("privacy-mode") && privacy_.empty()) privacy_ = "privacy_mode_impl_mag";
    notify();
  } else if (name == "portable_service_running") {
    elevation_offered_ = !isTrue(e, "running");
  } else if (name == "fingerprint") {
    fingerprint_ = text(e, "fingerprint");
  } else if (name == "record_status") {
    recording_ = isTrue(e, "start");
    notify();
  } else if (name == "on_voice_call_waiting") {
    voice = Voice::Waiting, notify();
  } else if (name == "on_voice_call_started") {
    voice = Voice::On, notify();
  } else if (name == "on_voice_call_closed") {
    voice = Voice::None, notify();
    if (const std::string why = text(e, "reason"); !why.empty()) ui().toast(tr(why));
  } else if (name == "on_voice_call_incoming") {
    voice = Voice::Incoming, notify();
  } else if (name == "set_multiple_windows_session") {
    // Windows with several people logged in: whose screen it is to be.
    std::vector<Choice> choices;
    for (const auto &s : parse(text(e, "windows_sessions"))) choices.push_back({text(s, "sid"), text(s, "name")});
    if (choices.empty()) return;
    Dialog d;
    d.tag = uuid_;
    d.title = tr("Select a session");
    d.locked = true;
    d.items = {Item::words(tr("Please select the session you want to connect to")), Item::radio("sid", choices[0].value, choices)};
    d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("Connect")}};
    d.submit = "ok", d.cancel = "cancel";
    d.answer = [this](const std::string &button, const json &values) -> std::string {
      if (button != "ok") return close(), "";
      ask("session_send_selected_session_id", text(values, "sid"));
      waitDialog(tr("Connecting..."), "");
      return "";
    };
    present(d);
  } else if (name == "shortcut_triggered") {
    shortcut(text(e, "action"));
  } else if (name == "switch_back" || name == "close_connection") {
    close();
  } else if (name == "terminal_response") {
    if (terminal) terminal->onEvent(e);
  }
}

void Session::onPeer(const json &e) {
  ui().closeDialog(uuid_);
  const int before = peer_.known ? peer_.current : -1;
  peer_.known = true;
  peer_.version = text(e, "version");
  peer_.user = text(e, "username");
  peer_.host = text(e, "hostname");
  peer_.platform = text(e, "platform");
  peer_.sas = isTrue(e, "sas_enabled");
  peer_.current = number(e, "current_display");
  peer_.privacy_mode = isTrue(parse(text(e, "features")), "privacy_mode");
  peer_.additions = parse(text(e, "platform_additions"));
  if (!peer_.additions.is_object()) peer_.additions = json::object();
  peer_.resolutions.clear();
  if (const json list = parse(text(e, "resolutions")); list.is_array())
    for (const auto &r : list) peer_.resolutions.push_back({number(r, "width"), number(r, "height")});
  peer_.displays.clear();
  if (const json list = parse(text(e, "displays")); list.is_array())
    for (const auto &d : list) peer_.displays.push_back(displayOf(d));
  core::later({}, "main_load_recent_peers");
  retry_seconds_ = 1;

  if (target_.kind == Kind::Files) {
    waiting_ = false;
    files->ready();
  } else if (target_.kind == Kind::Terminal) {
    waiting_ = false;
    terminal->ready();
  } else {
    waiting_ = !peer_.displays.empty();
    // The way of touching is one for all devices; an Android device is touched.
    const std::string mode = options::local("touch-mode");
    gestures.remote_touch = peer_.android();
    gestures.touch_mode = peer_.android() || (mode.empty() ? option("touch-mode") == "Y" : mode == "Y");
    view_only_ = toggled("view-only");
    shows_quality_ = toggled("show-quality-monitor");
    canvas.locked = false;
    if (peer_.displays.empty()) {
      message("error", "Connection Error", "No displays", "", true);
      return;
    }
    if (peer_.current >= int(peer_.displays.size())) peer_.current = 0;
    applyViewStyle();
    showDisplay();
    if (before > 0 && before < int(peer_.displays.size()) && before != peer_.current) {
      // After connecting again, back to the display that was being looked at.
      peer_.current = before;
      ask("session_switch_display", false, std::vector<int>{before});
      showDisplay();
    }
  }
  notify();
}

void Session::onDisplay(const json &e) {
  const int index = number(e, "display");
  if (index < 0 || index >= int(peer_.displays.size())) return;
  Display d = displayOf(e);
  d.scale = peer_.displays[index].scale;
  peer_.displays[index] = d;
  if (const json list = parse(text(e, "resolutions")); list.is_array() && !list.empty()) {
    peer_.resolutions.clear();
    for (const auto &r : list) peer_.resolutions.push_back({number(r, "width"), number(r, "height")});
  }
  if (index == peer_.current) showDisplay();
  notify();
}

void Session::showDisplay() {
  if (peer_.current >= int(peer_.displays.size())) return;
  const Display &d = peer_.displays[peer_.current];
  // Linux counts its desktop in scaled pixels, the others in real ones.
  const double s = peer_.linux_() ? d.scale : 1;
  canvas.setDisplay({d.x, d.y, std::floor(d.width / s), std::floor(d.height / s)});
}

void Session::applyViewStyle() {
  std::string style = str(ask("session_get_view_style"));
  double custom = 1;
  if (style == "custom") {
    const json percent = core::call("session_get_flutter_option", uuid_, "custom_scale_percent");
    custom = std::max(5, number(json{{"p", percent}}, "p", 100)) / 100.0;
  }
  canvas.setStyle(style.empty() ? "adaptive" : style, custom);
}

// Dialogs --------------------------------------------------------------------

void Session::waitDialog(const std::string &title, const std::string &text) {
  Dialog d;
  d.tag = uuid_;
  d.icon = "wait";
  d.title = title;
  d.text = text;
  d.locked = true;
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}};
  d.cancel = "cancel";
  d.answer = [this](const std::string &, const json &) -> std::string { return close(), ""; };
  present(d);
}

void Session::reconnect(bool relay) {
  if (over_) return;
  gestures.cancel();
  permissions_.clear();
  waiting_ = true;
  transport_ready_ = false;
  // The core keeps an explicit relay choice for this session across retries.
  if (relay) target_.relay = true;
  askLater({}, "session_reconnect", relay);
  waitDialog(tr("Connecting..."), "");
  notify();
}

void Session::onMessage(const json &e) {
  const std::string type = text(e, "type"), title = text(e, "title"), body = text(e, "text"), link = text(e, "link");
  const bool offerRelay = type == "error" && title == "Connection Error" && rendezvousReopenFailed(body)
                       && !transport_ready_ && !peer_.known && !target_.relay
                       && call("main_get_peer_option_sync", target_.id, "force-always-relay") != "Y"
                       && !options::on("allow-websocket");
  if (type == "re-input-password") {
    Dialog d;
    d.tag = uuid_;
    d.icon = "error";
    d.title = tr(title), d.text = translated(body);
    d.locked = true;
    d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "retry", tr("Retry")}};
    d.submit = "retry", d.cancel = "cancel";
    d.answer = [this](const std::string &button, const json &) -> std::string {
      if (button != "retry") return close(), "";
      enterPassword(false, true);
      return "";
    };
    present(d);
  } else if (type == "input-password") {
    enterPassword(false, true);
  } else if (type == "input-2fa") {
    enter2fa();
  } else if (type == "terminal-admin-login" || type == "terminal-admin-login-request-approval") {
    enterPassword(true, false);
  } else if (type == "terminal-admin-login-password") {
    enterPassword(true, true);
  } else if (type == "restarting" || type == "restarting-show") {
    reconnect(false);
  } else if (type == "wait-remote-accept-nook") {
    waitDialog(tr(title), translated(body));
  } else if (type == "wait-uac" || type == "on-uac" || type == "on-foreground-elevated") {
    Dialog d;
    d.tag = uuid_;
    d.icon = "info";
    d.title = tr(title), d.text = translated(type == "wait-uac" ? "wait_accept_uac_tip" : body);
    d.buttons = {{Button::Plain, "close", tr("Wait")}};
    if (type != "wait-uac") d.buttons.push_back({Button::Suggested, "elevate", tr("Request Elevation")});
    d.answer = [this](const std::string &button, const json &) -> std::string {
      if (button == "elevate") elevation();
      return "";
    };
    present(d);
  } else if (type == "elevation-error") {
    Dialog d;
    d.tag = uuid_;
    d.icon = "error";
    d.title = tr(title), d.text = translated(body);
    d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "retry", tr("Retry")}};
    d.answer = [this](const std::string &button, const json &) -> std::string {
      if (button == "retry") elevation();
      return "";
    };
    present(d);
  } else if (offerRelay || type == "relay-hint" || type == "relay-hint2") {
    Dialog d;
    d.tag = uuid_;
    d.icon = "error";
    d.title = tr(title);
    d.text = offerRelay
        ? tr("Could not reconnect to the ID server. Retry or use a relay from the start.")
        : translated(body) + "\n\n" + tr("relay_hint_tip");
    d.locked = true;
    d.buttons = {{Button::Plain, "cancel", tr("Close")},
                 {Button::Plain, "retry", tr("Retry")},
                 {Button::Suggested, "relay", tr("Connect via relay")}};
    d.cancel = "cancel";
    d.answer = [this](const std::string &button, const json &) -> std::string {
      if (button == "relay" || button == "retry")
        reconnect(button == "relay");
      else
        close();
      return "";
    };
    present(d);
  } else if (body == "Connected, waiting for image...") {
    if (waiting_) waitDialog(tr(title), translated(body));
    askLater({}, "session_on_waiting_for_image_dialog_show");
  } else {
    message(type, title, body, link, isTrue(e, "hasRetry"));
  }
}

// The box of upstream's common.dart: which buttons it has is in its type.
void Session::message(const std::string &type, const std::string &title, const std::string &body, const std::string &link,
                      bool retry) {
  auto has = [&](const char *word) { return type.find(word) != std::string::npos; };
  Dialog d;
  d.tag = uuid_;
  d.icon = has("error") ? "error" : has("warning") || has("insecure") ? "warning" : has("question") ? "question" : "info";
  d.title = tr(title);
  d.text = translated(body);
  if (has("insecure-connection")) {
    d.locked = true;
    d.buttons = {{Button::Plain, "go", tr("Continue")}, {Button::Destructive, "stop", tr("Disconnect")}};
    d.submit = d.cancel = "stop";
    d.answer = [this](const std::string &button, const json &) -> std::string {
      ask("session_set_common", "continue-insecure-connection", button == "go" ? "Y" : "N");
      if (button != "go") close();
      return "";
    };
    present(d);
    return;
  }
  if (link.rfind("http", 0) == 0) d.buttons.push_back({Button::Plain, "link", tr("JumpLink")});
  if (retry && title == "Connection Error") {
    d.buttons.push_back({Button::Plain, "retry", tr("Reconnect")});
    d.counting = "retry";
    d.seconds = retry_seconds_;
    retry_seconds_ = std::min(retry_seconds_ * 2, 64);
  } else {
    retry_seconds_ = 1;
  }
  if (has("hasclose")) d.buttons.push_back({Button::Plain, "dismiss", tr("Close")});
  if (!has("error") && !has("nocancel")) d.buttons.push_back({Button::Plain, "dismiss", tr("Cancel")});
  if (type != "connecting" && type != "success" && !has("nook")) {
    d.buttons.push_back({Button::Suggested, "ok", tr("OK")});
    d.submit = "ok";
  }
  const bool custom = has("custom");
  d.locked = !custom;
  d.answer = [this, custom, link](const std::string &button, const json &) -> std::string {
    if (button == "link") {
      ui().openLink(link);
    } else if (button == "retry") {
      reconnect(false);
    } else if (button == "ok" && !custom) {
      close();
    }
    return "";
  };
  present(d);
}

void Session::enterPassword(bool os_account, bool password) {
  Dialog d;
  d.tag = uuid_;
  d.icon = "password";
  d.title = tr("Password Required");
  d.locked = true;
  if (os_account) {
    d.items.push_back(Item::words(tr("terminal-admin-login-tip")));
    d.items.push_back(Item::entry("os_user", tr("Username")));
    d.items.push_back(Item::password("os_password", tr("Password")));
  }
  if (password) {
    if (os_account) d.items.push_back(Item::words(tr("verify_rustdesk_password_tip")));
    d.items.push_back(Item::password("password", tr("Password")));
    d.items.push_back(Item::check("remember", tr("Remember password"), ask("session_get_remember") == true));
  }
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok", d.cancel = "cancel";
  d.answer = [this, os_account, password](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return close(), "";
    if (os_account && text(v, "os_user").empty()) return tr("Empty Username");
    if (password && text(v, "password").empty()) return tr("Empty Password");
    askLater({}, "session_login", text(v, "os_user"), text(v, "os_password"), text(v, "password"), isTrue(v, "remember"));
    waitDialog(tr("Logging in..."), "");
    return "";
  };
  present(d);
}

void Session::enter2fa() {
  Dialog d;
  d.tag = uuid_;
  d.icon = "password";
  d.title = tr("enter-2fa-title");
  d.locked = true;
  Item code = Item::entry("code", tr("Verification code"));
  code.digits = true;
  d.items = {code};
  if (ask("session_get_enable_trusted_devices") == true) d.items.push_back(Item::check("trust", tr("Trust this device"), false));
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok", d.cancel = "cancel";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return close(), "";
    if (text(v, "code").size() != 6) return tr("wrong-2fa-code");
    askLater({}, "session_send2fa", text(v, "code"), isTrue(v, "trust"));
    waitDialog(tr("Logging in..."), "");
    return "";
  };
  present(d);
}

void Session::elevation() {
  Dialog d;
  d.tag = uuid_ + "-elevation";
  d.icon = "question";
  d.title = tr("Request Elevation");
  Item user = Item::entry("user", tr("Username"));
  Item password = Item::password("password", tr("Password"));
  user.only_when = password.only_when = "how=logon";
  d.items = {Item::radio("how", "direct", {{"direct", tr("Ask the remote user for authentication")},
                                           {"logon", tr("Transmit the username and password of administrator")}}),
             user, password, Item::words(tr("still_click_uac_tip"), true)};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    if (text(v, "how") == "logon") {
      if (text(v, "user").empty()) return tr("Empty Username");
      if (text(v, "password").empty()) return tr("Empty Password");
      askLater({}, "session_elevate_with_logon", text(v, "user"), text(v, "password"));
    } else {
      askLater({}, "session_elevate_direct");
    }
    return "";
  };
  present(d);
}

void Session::osPassword(bool edit) {
  const std::string saved = option("os-password");
  if (!edit && !saved.empty()) {
    askLater({}, "session_input_os_password", saved);
    return;
  }
  Dialog d;
  d.tag = uuid_ + "-os";
  d.icon = "password";
  d.title = tr("OS Password");
  Item password = Item::password("password", tr("Password"));
  password.value = saved;
  d.items = {password, Item::check("auto", tr("Auto Login"), !option("auto-login").empty())};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this, edit](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    const std::string password = text(v, "password");
    ask("session_peer_option", "os-password", password);
    ask("session_peer_option", "auto-login", isTrue(v, "auto") ? "Y" : "");
    if (!edit && !password.empty()) askLater({}, "session_input_os_password", password);
    return "";
  };
  present(d);
}

// Options --------------------------------------------------------------------

bool Session::toggled(const std::string &option) { return ask("session_get_toggle_option_sync", option) == true; }
void Session::toggle(const std::string &option) { ask("session_toggle_option", option); }
std::string Session::option(const std::string &name) { return str(ask("session_get_option", name)); }

void Session::setTouchMode(bool on) {
  gestures.cancel();
  gestures.touch_mode = on;
  options::setLocal("touch-mode", on ? "Y" : "N");
  notify();
}

void Session::customQuality() {
  const json saved = ask("session_get_custom_image_quality");
  const int quality = saved.is_array() && !saved.empty() ? saved[0].get<int>() : 50;
  const std::string fps = option("custom-fps");
  Dialog d;
  d.tag = uuid_ + "-quality";
  d.title = tr("Custom Image Quality");
  Item bitrate, frames;
  bitrate.kind = frames.kind = Item::Slider;
  bitrate.key = "quality", bitrate.label = tr("Bitrate"), bitrate.unit = "%";
  bitrate.from = 10, bitrate.to = std::max(100, quality), bitrate.value = std::to_string(quality);
  frames.key = "fps", frames.label = "FPS";
  frames.from = 5, frames.to = 120, frames.value = fps.empty() ? "30" : fps;
  d.items = {bitrate, frames};
  d.buttons = {{Button::Plain, "close", tr("Close")}};
  d.changed = [this](const std::string &key, const std::string &value) {
    const int v = int(std::lround(g_ascii_strtod(value.c_str(), nullptr)));
    if (key == "quality") askLater({}, "session_set_custom_image_quality", v);
    if (key == "fps") askLater({}, "session_set_custom_fps", v);
  };
  present(d);
}

// The sheet behind the screen button of the toolbar.
void Session::showDisplayOptions() {
  Dialog d;
  d.tag = uuid_ + "-display";
  d.items = displayItems();
  d.buttons = {{Button::Plain, "close", tr("Close")}};
  d.changed = [this](const std::string &key, const std::string &value) { setDisplayOption(key, value); };
  present(d);
}

std::vector<Item> Session::displayItems() {
  Dialog d;
  if (const std::string s = security(); !s.empty()) d.items.push_back(Item::words(s, true));

  if (peer_.displays.size() > 1) {
    Item screens;
    screens.kind = Item::Tiles;
    screens.key = "display";
    screens.value = std::to_string(peer_.current);
    for (size_t i = 0; i < peer_.displays.size(); ++i) screens.choices.push_back({std::to_string(i), std::to_string(i + 1)});
    d.items.push_back(screens);
  }
  if (!d.items.empty()) d.items.push_back(Item::separator());

  d.items.push_back(Item::radio("style", str(ask("session_get_view_style")),
                                {{"original", tr("Scale original")}, {"adaptive", tr("Scale adaptive")}, {"custom", tr("Scale custom")}}));
  Item zoom;
  zoom.kind = Item::Slider;
  zoom.key = "zoom", zoom.unit = "%", zoom.from = 5, zoom.to = 400, zoom.step = 5;
  const json percent = core::call("session_get_flutter_option", uuid_, "custom_scale_percent");
  zoom.value = percent.is_string() && !str(percent).empty() ? str(percent) : "100";
  zoom.only_when = "style=custom";
  d.items.push_back(zoom);
  d.items.push_back(Item::separator());

  d.items.push_back(Item::radio("quality", str(ask("session_get_image_quality")),
                                {{"best", tr("Good image quality")},
                                 {"balanced", tr("Balanced")},
                                 {"low", tr("Optimize reaction time")},
                                 {"custom", tr("Custom")}}));
  d.items.push_back(Item::separator());

  const json codecs = parse(str(ask("session_alternative_codecs")));
  if (isTrue(codecs, "vp8") || isTrue(codecs, "av1") || isTrue(codecs, "h264") || isTrue(codecs, "h265")) {
    std::string now = option("codec-preference");
    if (now.empty()) now = "auto";
    std::vector<Choice> list{{"auto", tr("Auto") + (now == "auto" && !quality_.codec.empty() ? " (" + quality_.codec + ")" : "")}};
    if (isTrue(codecs, "vp8")) list.push_back({"vp8", "VP8"});
    list.push_back({"vp9", "VP9"});
    if (isTrue(codecs, "av1")) list.push_back({"av1", "AV1"});
    if (isTrue(codecs, "h264")) list.push_back({"h264", "H264"});
    if (isTrue(codecs, "h265")) list.push_back({"h265", "H265"});
    d.items.push_back(Item::radio("codec", now, list));
    d.items.push_back(Item::separator());
  }

  const bool desktop = target_.kind == Kind::Desktop;
  if (desktop && allowed("keyboard") && peer_.resolutions.size() > 1) {
    Item r;
    r.kind = Item::Link, r.label = tr("Resolution");
    r.run = [this] { resolutionMenu(); };
    d.items.push_back(r);
    d.items.push_back(Item::separator());
  }

  if (desktop && !pointerHidden() && !peer_.wayland())
    d.items.push_back(Item::check("t:show-remote-cursor", tr("Show remote cursor"), toggled("show-remote-cursor"), !view_only_));
  if (desktop && !pointerHidden() && peer_.displays.size() > 1 && !peer_.wayland())
    d.items.push_back(Item::check("t:follow-remote-cursor", tr("Follow remote cursor"), toggled("follow-remote-cursor")));
  if (desktop && peer_.displays.size() > 1)
    d.items.push_back(Item::check("t:follow-remote-window", tr("Follow remote window focus"), toggled("follow-remote-window")));

  d.items.push_back(Item::check("lock-canvas", tr("Lock canvas"), canvas.locked));
  d.items.push_back(Item::check("t:show-quality-monitor", tr("Show quality monitor"), toggled("show-quality-monitor")));
  if (desktop) {
    if (allowed("audio")) d.items.push_back(Item::check("t:disable-audio", tr("Mute"), toggled("disable-audio")));
    if (allowed("keyboard") && allowed("clipboard"))
      d.items.push_back(Item::check("t:disable-clipboard", tr("Disable clipboard"), view_only_ || toggled("disable-clipboard"), !view_only_));
    if (allowed("keyboard") && !peer_.android())
      d.items.push_back(Item::check("t:lock-after-session-end", tr("Lock after session end"), toggled("lock-after-session-end"), !view_only_));
  }
  if (quality_.codec == "AV1" || quality_.codec == "VP9")
    d.items.push_back(Item::check("t:i444", tr("True color (4:4:4)"), toggled("i444")));
  if (desktop && allowed("keyboard")) {
    if (peer_.mac())
      d.items.push_back(Item::check("t:allow_swap_key", tr("Swap control-command key"), toggled("allow_swap_key"), !view_only_));
    std::string reverse = str(ask("session_get_reverse_mouse_wheel_sync"));
    if (reverse.empty()) reverse = options::preset("reverse_mouse_wheel");
    d.items.push_back(Item::check("reverse-wheel", tr("Reverse mouse wheel"), reverse == "Y", !view_only_));
    d.items.push_back(Item::check("t:swap-left-right-mouse", tr("swap-left-right-mouse"), toggled("swap-left-right-mouse"), !view_only_));
  }
  if (desktop) d.items.push_back(Item::check("t:view-only", tr("View Mode"), view_only_));
  if (desktop && peer_.privacy_mode && allowed("keyboard") && (allowed("privacy_mode") || !privacy_.empty())) {
    const json ways = peer_.additions.value("supported_privacy_mode_impl", json());
    if (ways.is_array() && ways.size() > 1) {
      Item p;
      p.kind = Item::Link, p.label = tr("Privacy mode");
      p.run = [this] { privacyMenu(); };
      d.items.push_back(p);
    } else if (!ways.is_array() || ways.size() == 1) {
      d.items.push_back(Item::check("privacy", tr("Privacy mode"), !privacy_.empty(), !view_only_));
    }
  }
  if (desktop && virtualDisplays()) {
    Item v;
    v.kind = Item::Link, v.label = tr("Virtual display");
    v.run = [this] { askVirtualDisplays(); };
    d.items.push_back(v);
  }
  return d.items;
}

void Session::setDisplayOption(const std::string &key, const std::string &value) {
  const bool on = value == "Y";
  if (key == "display") {
    const int i = std::atoi(value.c_str());
    if (i == peer_.current) return;
    showDisplay(i);
    ui().closeDialog(uuid_ + "-display");
  } else if (key == "style") {
    ask("session_set_view_style", value);
    applyViewStyle();
  } else if (key == "zoom") {
    core::call("session_set_flutter_option", uuid_, "custom_scale_percent", std::to_string(int(std::lround(g_ascii_strtod(value.c_str(), nullptr)))));
    applyViewStyle();
  } else if (key == "quality") {
    askLater({}, "session_set_image_quality", value);
    if (value == "custom") customQuality();
  } else if (key == "codec") {
    ask("session_peer_option", "codec-preference", value);
    askLater({}, "session_change_prefer_codec");
  } else if (key == "lock-canvas") {
    canvas.locked = on;
  } else if (key == "reverse-wheel") {
    ask("session_set_reverse_mouse_wheel", value == "Y" ? "Y" : "N");
  } else if (key == "privacy") {
    const json ways = peer_.additions.value("supported_privacy_mode_impl", json());
    if (ways.is_array() && !ways.empty()) {
      askLater({}, "session_toggle_privacy_mode", str(ways[0][0]), on);
    } else {
      toggle("privacy-mode");
    }
  } else if (key.rfind("t:", 0) == 0) {
    const std::string name = key.substr(2);
    if (toggled(name) != on) toggle(name);
    if (name == "show-quality-monitor") shows_quality_ = toggled(name);
    if (name == "view-only") view_only_ = toggled(name);
    if (name == "i444") askLater({}, "session_change_prefer_codec");
  }
  notify();
}

void Session::showDisplay(int i) {
  peer_.current = i;
  ask("session_switch_display", false, std::vector<int>{i});
  showDisplay();
}

// The displays that a Windows device can pretend to have.
bool Session::virtualDisplays() const {
  const std::string driver = text(peer_.additions, "idd_impl");
  return peer_.windows() && isTrue(peer_.additions, "is_installed") && (driver == "rustdesk_idd" || driver == "amyuni_idd");
}

void Session::askVirtualDisplays() {
  constexpr int kMost = 4, kAll = -1;
  const bool one_by_one = text(peer_.additions, "idd_impl") == "rustdesk_idd", still = privacy_.empty();
  auto turn = [this](int which, bool on) { askLater({}, "session_toggle_virtual_display", which, on); };
  Dialog d;
  d.tag = uuid_ + "-virtual";
  d.title = tr("Virtual display");
  if (one_by_one) {
    const json there = peer_.additions.value("rustdesk_virtual_displays", json::array());
    for (int i = 1; i <= kMost; ++i)
      d.items.push_back(Item::check(std::to_string(i), tr("Virtual display") + " " + std::to_string(i), std::find(there.begin(), there.end(), json(i)) != there.end(), still));
    d.changed = [turn](const std::string &key, const std::string &value) { turn(std::atoi(key.c_str()), value == "Y"); };
  } else {
    // This driver only knows of one more and one less.
    Item n;
    n.kind = Item::Tiles, n.key = "count", n.value = std::to_string(number(peer_.additions, "amyuni_virtual_displays")), n.enabled = still;
    for (int i = 0; i <= kMost; ++i) n.choices.push_back({std::to_string(i), std::to_string(i), still});
    d.items = {n};
    d.changed = [turn, now = std::atoi(n.value.c_str())](const std::string &, const std::string &value) mutable {
      const int wanted = std::atoi(value.c_str());
      for (; now < wanted; ++now) turn(0, true);
      for (; now > wanted; --now) turn(0, false);
    };
  }
  d.buttons = {{Button::Plain, "none", tr("Plug out all")}, {Button::Plain, "close", tr("Close")}};
  d.answer = [turn, still](const std::string &button, const json &) -> std::string {
    if (button == "none" && still) turn(kAll, false);
    return "";
  };
  present(d);
}

// What a shortcut does is what its place in the menus does, and only while it
// can be done from there.
void Session::shortcut(const std::string &id) {
  if (over_ || !peer_.known || target_.kind != Kind::Desktop) return;
  static const std::map<std::string, std::pair<const char *, const char *>> options = {
      {"view_mode_original", {"style", "original"}}, {"view_mode_adaptive", {"style", "adaptive"}}, {"view_mode_custom", {"style", "custom"}},
      {"image_quality_best", {"quality", "best"}}, {"image_quality_balanced", {"quality", "balanced"}}, {"image_quality_low", {"quality", "low"}},
      {"codec_auto", {"codec", "auto"}}, {"codec_vp8", {"codec", "vp8"}}, {"codec_vp9", {"codec", "vp9"}}, {"codec_av1", {"codec", "av1"}},
      {"codec_h264", {"codec", "h264"}}, {"codec_h265", {"codec", "h265"}},
      {"toggle_show_remote_cursor", {"t:show-remote-cursor", nullptr}}, {"toggle_follow_remote_cursor", {"t:follow-remote-cursor", nullptr}},
      {"toggle_follow_remote_window", {"t:follow-remote-window", nullptr}}, {"toggle_quality_monitor", {"t:show-quality-monitor", nullptr}},
      {"toggle_mute", {"t:disable-audio", nullptr}}, {"toggle_disable_clipboard", {"t:disable-clipboard", nullptr}},
      {"toggle_lock_after_session_end", {"t:lock-after-session-end", nullptr}}, {"toggle_true_color", {"t:i444", nullptr}},
      {"toggle_view_only", {"t:view-only", nullptr}}, {"toggle_swap_ctrl_cmd", {"t:allow_swap_key", nullptr}},
      {"toggle_reverse_mouse_wheel", {"reverse-wheel", nullptr}}, {"toggle_swap_left_right_mouse", {"t:swap-left-right-mouse", nullptr}}};
  if (auto o = options.find(id); o != options.end()) {
    const auto [key, value] = o->second;
    for (const Item &i : displayItems()) {
      if (i.key != key || !i.enabled) continue;
      if (!value) {
        setDisplayOption(key, i.value == "Y" ? "" : "Y");
        ui().toast(i.label + ": " + tr(i.value == "Y" ? "Off" : "On"));
      } else {
        for (const Choice &c : i.choices)
          if (c.value == value && c.enabled) setDisplayOption(key, value), ui().toast(c.label);
      }
      return;
    }
    return;
  }
  if (id == "switch_display_next" || id == "switch_display_prev") {
    const int count = int(peer_.displays.size());
    if (count > 1 && privacy_.empty()) showDisplay((peer_.current + (id == "switch_display_next" ? 1 : count - 1)) % count), notify();
  } else if (id == "toggle_chat") {
    if (view_) view_->toggleChat();
  } else if (id == "toggle_voice_call") {
    if (voice == Voice::On || voice == Voice::Waiting) {
      askLater({}, "session_close_voice_call");
    } else if (voice == Voice::None) {
      askLater({}, "session_request_voice_call");
    }
  } else if (id == "plug_out_all_virtual_displays") {
    if (virtualDisplays() && privacy_.empty()) askLater({}, "session_toggle_virtual_display", -1, false);
  } else if (id == "privacy_mode_1" || id == "privacy_mode_2") {
    togglePrivacy(id == "privacy_mode_1" ? "privacy_mode_impl_mag_tip" : "privacy_mode_impl_virtual_display_tip");
  } else {
    for (const MenuItem &m : actions())
      if (m.id == id && m.enabled) return m.run();
  }
}

void Session::togglePrivacy(const std::string &name) {
  if (view_only_ || (privacy_.empty() && (!peer_.privacy_mode || !allowed("keyboard") || !allowed("privacy_mode")))) return;
  const json ways = peer_.additions.value("supported_privacy_mode_impl", json());
  if (!ways.is_array()) {
    if (name == "privacy_mode_impl_mag_tip") toggle("privacy-mode");
    return;
  }
  for (const auto &way : ways)
    if (way.is_array() && way.size() > 1 && str(way[1]) == name) askLater({}, "session_toggle_privacy_mode", str(way[0]), privacy_ != str(way[0]));
}

void Session::resolutionMenu() {
  std::vector<Choice> list;
  for (const auto &[w, h] : peer_.resolutions) {
    const std::string size = std::to_string(w) + "x" + std::to_string(h);
    list.push_back({size, size});
  }
  const Display &d = peer_.displays[peer_.current];
  choose(tr("Resolution"), std::to_string(d.width) + "x" + std::to_string(d.height), list, [this, self = shared_from_this()](const std::string &v) {
    const size_t x = v.find('x');
    askLater({}, "session_change_resolution", peer_.current, std::atoi(v.c_str()), std::atoi(v.c_str() + x + 1));
  });
}

void Session::privacyMenu() {
  std::vector<Choice> list{{"", tr("Off")}};
  for (const auto &way : peer_.additions.value("supported_privacy_mode_impl", json::array()))
    if (way.is_array() && way.size() > 1) list.push_back({str(way[0]), tr(str(way[1]))});
  choose(tr("Privacy mode"), privacy_, list, [this, self = shared_from_this()](const std::string &v) {
    if (v.empty()) {
      askLater({}, "session_toggle_privacy_mode", privacy_, false);
    } else {
      askLater({}, "session_toggle_privacy_mode", v, true);
    }
  });
}

// The menu of the three dots.
Menu Session::actions() {
  Menu m;
  const bool desktop = target_.kind == Kind::Desktop;
  auto add = [&](const std::string &label, const char *icon, std::function<void()> run, const char *id = "") {
    m.push_back({label, icon, std::move(run)});
    m.back().id = id;
  };
  if (peer_.android() && desktop && allowed("keyboard")) {
    auto tap = [this](const char *b) { return [this, b] { button(b, true), button(b, false); }; };
    const auto self = weak_from_this();
    add(tr("Back"), "back", tap("back"));
    add(tr("Home"), "home", tap("wheel"));
    add(tr("Apps"), "apps", [this, self] {
      button("wheel", true);  // held for a moment, it is the button of the open apps
      g_timeout_add_full(G_PRIORITY_DEFAULT, 500, [](gpointer p) -> gboolean {
        if (auto s = static_cast<std::weak_ptr<Session> *>(p)->lock()) s->button("wheel", false);
        return G_SOURCE_REMOVE;
      }, new std::weak_ptr<Session>(self), [](gpointer p) { delete static_cast<std::weak_ptr<Session> *>(p); });
    });
    m.push_back({}), m.back().separator = true;
  }
  if (desktop && allowed("keyboard")) {
    if (elevation_offered_ && peer_.windows()) add(tr("Request Elevation"), "shield", [this] { elevation(); });
    add(tr("OS Password"), "password", [this] { osPassword(false); });
    if (!option("os-password").empty()) add(tr("OS Password") + " · " + tr("Edit"), "edit", [this] { osPassword(true); });
    if (!peer_.android())
      add(tr("Send clipboard keystrokes"), "paste", [this] {
        beforeTyping([this] {
          ui().paste([this, self = shared_from_this()](const std::string &s) {
            if (!s.empty()) type(s);
          });
        });
      }, "send_clipboard_keystrokes");
  }
  if (desktop) add(tr("Reset canvas"), "fit", [this] { ask("session_set_view_style", "adaptive"), applyViewStyle(), canvas.reset(); }, "reset_canvas");
  if (desktop && mayControl() && (peer_.linux_() || peer_.sas))
    add(tr("Insert Ctrl + Alt + Del"), "keyboard", [this] { askLater({}, "session_ctrl_alt_del"); }, "send_ctrl_alt_del");
  if (desktop && allowed("restart") && (peer_.linux_() || peer_.windows() || peer_.mac()))
    add(tr("Restart remote device"), "restart", [this] {
      confirm(tr("Restart remote device"),
              tr("Are you sure you want to restart") + "\n" + peer_.user + "@" + peer_.host + " (" + target_.id + ")?",
              [this, self = shared_from_this()] { askLater({}, "session_restart_remote_device"); }, true);
    }, "restart_remote");
  if (desktop && mayControl()) add(tr("Insert Lock"), "lock", [this] { askLater({}, "session_lock_screen"); }, "insert_lock");
  if (desktop && allowed("keyboard") && allowed("block_input") && peer_.windows())
    add(tr(blocked_input_ ? "Unblock user input" : "Block user input"), "block", [this] {
      toggle(blocked_input_ ? "unblock-input" : "block-input");
      blocked_input_ = !blocked_input_;
    }, "toggle_block_input");
  add(tr("Refresh"), "refresh", [this] { askLater({}, "session_refresh", peer_.current); }, "refresh");
  if (recording_ || allowed("recording"))
    add(tr(recording_ ? "Stop session recording" : "Start session recording"), recording_ ? "stop" : "record",
        [this] { askLater({}, "session_record_screen", !recording_); }, "toggle_recording");
  if (!fingerprint_.empty())
    add(tr("Copy Fingerprint"), "fingerprint", [this] { ui().copy(fingerprint_), ui().toast(tr("Copied")); });
  return held(m);
}

Menu Session::chatMenu() {
  Menu m;
  if (voice == Voice::None) {
    m.push_back({tr("Voice call"), "call", [this] { askLater({}, "session_request_voice_call"); }});
  } else {
    m.push_back({tr("End voice call"), "call_end", [this] { askLater({}, "session_close_voice_call"); }});
    m.back().destructive = true;
  }
  return held(m);
}

std::string Session::qualityText() const {
  std::string all;
  if (!shows_quality_ || !peer_.known) return all;
  const std::string &delay = quality_.delay, &rate = quality_.bitrate;
  for (const auto &[name, value] : {std::pair{"Speed", quality_.speed}, {"FPS", quality_.fps}, {"Delay", delay.empty() ? delay : delay + "ms"},
                                    {"Target Bitrate", rate.empty() ? rate : rate + "kb"}, {"Codec", quality_.codec}, {"Chroma", quality_.chroma}})
    all += (all.empty() ? "" : "\n") + std::string(name) + "  " + (value.empty() ? "-" : value);
  return all;
}

void Session::say(const std::string &what) {
  if (over_) return;
  chat.add(true, what);
  askLater({}, "session_send_chat", what);
}

// Input ----------------------------------------------------------------------

void Session::sendMouse(json m) {
  if (over_ || !peer_.known) return;
  if (ctrl) m["ctrl"] = "true";
  if (alt) m["alt"] = "true";
  if (shift) m["shift"] = "true";
  if (command) m["command"] = "true";
  ask("session_send_mouse", m.dump());
}

const Shape *Session::shape() const {
  auto found = shapes_.find(shape_id_);
  return found == shapes_.end() ? nullptr : &found->second;
}

void Session::hover(Point p) {
  if (mayControl()) canvas.hover(p);
}

void Session::button(const std::string &name, bool down) {
  if (mayControl()) sendMouse({{"type", down ? "down" : "up"}, {"buttons", name}});
}

void Session::wheel(int x, int y) {
  if (mayControl()) sendMouse({{"type", "wheel"}, {"x", std::to_string(x)}, {"y", std::to_string(y)}});
}

void Session::key(const std::string &name) {
  if (mayControl()) ask("session_input_key", name, false, true, alt, ctrl, shift, command);
}

// A plain letter goes as a key, so that the modifiers of the bar apply to it;
// the rest goes as text, whatever the layout of the other side has.
void Session::type(const std::string &s) {
  if (!mayControl() || s.empty()) return;
  const bool one = g_utf8_validate(s.c_str(), -1, nullptr) && g_utf8_strlen(s.c_str(), -1) == 1;
  if (one && (s.size() == 1 || ctrl || alt || command)) {
    key(s == "\n" ? "VK_RETURN" : s == " " ? "VK_SPACE" : s == "\t" ? "VK_TAB" : s);
  } else {
    ask("session_input_string", s);
  }
}

void Session::physicalKey(int code, bool down, bool caps_lock, bool num_lock) {
  if (!mayControl()) return;
  // Bit 1 is Caps Lock and bit 2 Num Lock, as in upstream's input_model.dart.
  const int locks = (caps_lock ? 1 << 1 : 0) | (num_lock ? 1 << 2 : 0);
  ask("session_handle_flutter_raw_key_event", "", code, code, locks, down);
}

bool Session::wanted() { return peer_.known && !peer_.android() && mayControl(); }

void Session::fingerDown(long id, Point p) {
  if (!mouse.begin(id, p)) gestures.begin(id, p);
}
void Session::fingerMoved(long id, Point p) {
  if (!mouse.update(id, p)) gestures.update(id, p);
}
void Session::fingerUp(long id) {
  if (!mouse.end(id)) gestures.end(id);
}
void Session::pushRelative(int dx, int dy) {
  if (mayControl()) sendMouse({{"type", "move_relative"}, {"x", std::to_string(dx)}, {"y", std::to_string(dy)}});
}
bool Session::relativeMouse() const {
  int v[3] = {};
  std::sscanf(peer_.version.c_str(), "%d.%d.%d", &v[0], &v[1], &v[2]);
  return allowed("keyboard") && !peer_.android() && std::make_tuple(v[0], v[1], v[2]) >= std::make_tuple(1, 4, 5);
}
void Session::fingersGone() { mouse.cancel(), gestures.cancel(); }

void Session::focus(bool in) {
  if (over_ || !peer_.known || target_.kind != Kind::Desktop) return;
  if (in) core::call("set_cur_session_id", uuid_);
  if (!in) fingersGone();
}

void Session::combine(const std::string &name) {
  bool &modifier = peer_.mac() ? command : ctrl;
  const bool before = modifier;
  modifier = true;
  key(name);
  modifier = before;
}

void Session::beforeTyping(std::function<void()> go) {
  const std::string remembered = str(core::call("main_get_peer_option_sync", target_.id, "allow-wayland-keyboard"));
  if (!peer_.wayland() || typing_allowed_ || remembered == "Y") return go();
  Dialog d;
  d.tag = uuid_ + "-typing";
  d.icon = "warning";
  d.title = tr("wayland-keyboard-input-disabled-tip");
  d.text = tr("wayland-keyboard-input-consent-tip");
  d.items = {Item::check("remember", tr("remember-wayland-keyboard-choice-tip"), false)};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [this, go = std::move(go)](const std::string &button, const json &v) -> std::string {
    if (button != "ok") return "";
    typing_allowed_ = true;
    if (isTrue(v, "remember")) core::call("main_set_peer_option_sync", target_.id, "allow-wayland-keyboard", "Y");
    go();
    return "";
  };
  present(d);
}

// From the gestures.
bool Session::moveTo(Point p) { return mayControl() && canvas.moveTo(p); }
void Session::press(Gestures::Button b, bool down) { button(b == Gestures::Left ? "left" : "right", down); }
void Session::push(double dx, double dy) {
  if (mayControl()) {
    canvas.push(dx, dy);
  } else {
    canvas.pan(dx, dy);  // only looking: the finger moves the picture
  }
}
void Session::drag(double dx, double dy) {
  if (mayControl()) canvas.drag(dx, dy);
}
void Session::pan(double dx, double dy) { canvas.pan(dx, dy); }
void Session::zoom(double factor, Point focus) { canvas.zoom(factor, focus); }
void Session::wheel(int steps) { wheel(0, steps); }
}  // namespace core
