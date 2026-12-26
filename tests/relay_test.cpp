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

// Exercise the frame bridge without GTK, a network or a phone.
rd_frame next_frame{};
int released = 0;
struct FrameView final : core::SessionView {
  GBytes *last = nullptr;
  int shown = 0;
  std::shared_ptr<const void> held;
  bool nativeFrame(std::shared_ptr<const void> b, int w, int h) override {
    CHECK(w == 4 && h == 2);
    held = std::move(b);
    return true;
  }
  ~FrameView() override { g_clear_pointer(&last, g_bytes_unref); }
  void frame(GBytes *bytes, int w, int h) override {
    CHECK((w == 4 && h == 2) || (w == 2 && h == 1));
    g_clear_pointer(&last, g_bytes_unref);
    last = g_bytes_ref(bytes);
    ++shown;
  }
  void canvasChanged() override {}
  void pointerChanged() override {}
  void changed() override {}
  void closed() override {}
};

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

void frameOwnership() {
  FrameView view;
  auto submit = [](size_t width, size_t height, size_t len, size_t display = 0, size_t divisor = 1, bool native = false) {
    auto *pixels = static_cast<uint8_t *>(g_malloc0(len));
    auto address = reinterpret_cast<uintptr_t>(pixels);
    next_frame = {pixels, len, width, height, pixels, divisor, nullptr};
    if (native) {
      next_frame.pixels = nullptr;
      next_frame.gst_buffer = pixels;
      next_frame.len = 0;
    }
    rd_session_event event{};
    event.kind = RD_FRAME;
    event.display = display;
    bridge.event(bridge.owner, &event);
    while (g_main_context_iteration(nullptr, FALSE)) {}
    CHECK(!next_frame.token);
    return address;
  };
  {
    Trial t;
    t.session->setView(&view);
    t.emit({{"name", "peer_info"}, {"displays", R"([{"width":4,"height":2}])"}, {"current_display", "0"}});
    submit(2, 4, 32);    // same byte count, stale orientation
    submit(4, 2, 31);    // truncated
    submit(4, 2, 32, 1); // another display
    CHECK(released == 3 && view.shown == 0);
    const auto ptr = submit(4, 2, 32);
    CHECK(released == 3 && view.shown == 1);
    CHECK(reinterpret_cast<uintptr_t>(g_bytes_get_data(view.last, nullptr)) == ptr);
    CHECK(!t.session->waitingForPicture());
    submit(4, 2, 32);
    CHECK(released == 4 && view.shown == 2);
    submit(4, 2, 8, 0, 0);
    submit(4, 2, 32, 0, 2);
    CHECK(released == 6 && view.shown == 2);
    submit(4, 2, 8, 0, 2);
    CHECK(released == 7 && view.shown == 3);
    const auto native = submit(4, 2, 1, 0, 1, true);
    CHECK(reinterpret_cast<uintptr_t>(view.held.get()) == native);
    t.session->setView(nullptr);
  }
  CHECK(released == 7 && g_bytes_get_size(view.last) == 8);
  g_clear_pointer(&view.last, g_bytes_unref);
  CHECK(released == 8);
  view.held.reset();
  CHECK(released == 9);
}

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
rd_frame rd_frame_take(const char *, size_t) {
  auto f = next_frame;
  next_frame = {};
  return f;
}
void rd_frame_release(void *p) { g_free(p); ++released; }
}

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--frames") { frameOwnership(); return 0; }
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
