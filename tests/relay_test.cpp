// Exercise the real session dialog and bridge calls without a network or a display.
#include <glib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "Session.h"
#include "rustdesk_core.h"

namespace {
using core::json;
using core::Session;
const std::string failure = "Failed to connect via relay server: Failed to connect to rendezvous server";
const std::string shown = failure + ": Please try later";

#define CHECK(condition)                                                     \
  do {                                                                       \
    if (!(condition)) {                                                      \
      std::fprintf(stderr, "FAILED %s:%d: %s\n", __func__, __LINE__, #condition); \
      std::exit(EXIT_FAILURE);                                               \
    }                                                                        \
  } while (0)

struct Bridge {
  bool saved = false, websocket = false;
  std::string uuid;
  void (*event)(void *, const rd_session_event *) = nullptr;
  void *owner = nullptr;
  std::vector<json> reconnects;
} bridge;

struct Screen : core::Ui {
  core::Dialog dialog;
  void showDialog(const core::Dialog &d) override { dialog = d; }
  void closeDialog(const std::string &tag) override {
    if (dialog.tag == tag) dialog = {};
  }
  void dialogBusy(const std::string &, bool, const std::string &) override {}
  void addItems(const std::string &, const std::vector<core::Item> &) override {}
  void toast(const std::string &) override {}
  void copy(const std::string &) override {}
  void paste(std::function<void(const std::string &)>) override {}
  void openLink(const std::string &) override {}
  void openSession(std::shared_ptr<Session>) override {}
  void openSettings(const std::string &) override {}
  void openScanner() override {}
  void pickFiles(bool, std::function<void(const std::vector<std::string> &)>) override {}
  void applyTheme(const std::string &) override {}
  void languageChanged() override {}
  void bringForward() override {}
  void keepAwake(bool) override {}

  bool has(const std::string &id) const {
    return std::any_of(dialog.buttons.begin(), dialog.buttons.end(), [&](const auto &b) { return b.id == id; });
  }
  void press(const std::string &id) {
    CHECK(has(id));
    auto answer = dialog.answer;  // answering can replace the dialog
    CHECK(answer && answer(id, json::object()).empty());
  }
};

struct Trial {
  Screen screen;
  std::shared_ptr<Session> session;
  explicit Trial(bool forced = false, bool saved = false) {
    bridge = {};
    bridge.saved = saved;
    core::setUi(&screen);
    core::Target t;
    t.id = "123456789";
    t.relay = forced;
    session = std::make_shared<Session>(t);
    session->start();
    CHECK(bridge.event && bridge.uuid == session->uuid());
  }
  ~Trial() {
    session->close();
    // The fake bridge can release the callback context once no more events can arrive.
    delete static_cast<std::weak_ptr<Session> *>(bridge.owner);
    core::setUi(nullptr);
  }
  void emit(const json &data) {
    const std::string payload = data.dump();
    rd_session_event e{};
    e.kind = RD_EVENT;
    e.text = payload.c_str();
    bridge.event(bridge.owner, &e);
    while (g_main_context_iteration(nullptr, FALSE)) {}
  }
  void message(const std::string &body, const std::string &type = "error", const std::string &title = "Connection Error") {
    emit({{"name", "msgbox"}, {"type", type}, {"title", title}, {"text", body}, {"link", ""}, {"hasRetry", "false"}});
  }
};

void choice(const std::string &body, const std::string &button) {
  Trial t;
  t.message(body);
  CHECK(t.screen.dialog.tag == t.session->uuid());
  CHECK(t.screen.has("cancel") && t.screen.has("retry") && t.screen.has("relay"));
  CHECK(t.screen.dialog.counting.empty() && bridge.reconnects.empty());
  t.screen.press(button);
  if (button == "cancel") {
    CHECK(t.session->over() && bridge.reconnects.empty());
    t.message(body);  // an event queued before close must not reopen the dialog
    CHECK(!t.screen.has("relay"));
    return;
  }
  CHECK(!t.session->over());
  CHECK(bridge.reconnects.size() == 1);
  CHECK(bridge.reconnects.front() == json::array({t.session->uuid(), button == "relay"}));
  if (button == "relay") {
    t.message(shown);
    CHECK(!t.screen.has("relay") && bridge.reconnects.size() == 1);
  }
}
}  // namespace

extern "C" {
char *rd_call(const char *function, const char *arguments) {
  std::string name(function);
  const auto args = json::parse(arguments);
  json value = "";
  if (name == "translate") value = args.at(0);
  if (name == "main_get_peer_option_sync" && args.at(0) == "123456789" && args.at(1) == "force-always-relay")
    value = bridge.saved ? "Y" : "";
  if (name == "main_get_option_sync" && args.at(0) == "allow-websocket") value = bridge.websocket ? "Y" : "";
  if (name == "session_add_sync") bridge.uuid = args.at(0).get<std::string>();
  const std::string answer = json{{"ok", value}}.dump();
  return g_strdup(answer.c_str());
}
void rd_free(char *answer) { g_free(answer); }
void rd_call_async(const char *function, const char *arguments, void (*done)(void *, const char *), void *owner) {
  if (std::string(function) == "session_reconnect") bridge.reconnects.push_back(json::parse(arguments));
  if (done) done(owner, R"({"ok":null})");
}
char *rd_session_start(const char *session, const char *, void (*event)(void *, const rd_session_event *), void *owner) {
  CHECK(bridge.uuid == session);
  bridge.event = event;
  bridge.owner = owner;
  return nullptr;
}
void rd_listen(const char *, void (*)(void *, const char *), void *) {}
const uint8_t *session_get_rgba(const char *, size_t) { return nullptr; }
}

int main() {
  for (const auto &body : {failure, shown})
    for (const char *button : {"relay", "retry", "cancel"}) choice(body, button);

  for (bool forced : {false, true}) {
    Trial t(forced, !forced);
    t.message(shown);
    CHECK(!t.screen.has("relay") && bridge.reconnects.empty());
  }
  {
    Trial t;
    bridge.websocket = true;
    t.message(shown);
    CHECK(!t.screen.has("relay") && bridge.reconnects.empty());
  }
  {
    Trial t;
    t.emit({{"name", "connection_ready"}, {"direct", "true"}, {"secure", "true"}});
    t.message(shown);
    CHECK(!t.screen.has("relay") && bridge.reconnects.empty());
  }
  {
    Trial t;
    for (const char *other : {"Wrong Password", "Key mismatch", "The connection is not allowed.",
                              "Remote desktop is offline", "Failed to connect via relay server: Failed to connect to relay server"}) {
      t.message(other);
      CHECK(!t.screen.has("relay") && t.screen.has("ok"));
    }
    t.message(shown, "error", "Login Error");
    CHECK(!t.screen.has("relay"));
    t.message("Wrong Password", "re-input-password", "Login Error");
    CHECK(t.screen.has("retry") && !t.screen.has("relay"));
    t.screen.press("retry");
    CHECK(t.screen.dialog.icon == "password" && bridge.reconnects.empty());
  }
  for (const char *kind : {"relay-hint", "relay-hint2"}) {
    Trial t;
    t.message("deadline has elapsed", kind);
    CHECK(t.screen.has("relay"));
  }
  std::puts("Relay session tests passed");
}
