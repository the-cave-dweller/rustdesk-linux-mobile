#include "Backend.h"

#include <glib.h>

#include <map>
#include <thread>
#include <unordered_map>

#include "rustdesk_core.h"

namespace core {
const std::string *ownText(const std::string &key, bool spanish);  // Texts.cpp
namespace {
struct Listener {
  std::string event;
  std::function<void(const json &)> f;
};
std::map<int, Listener> &listeners() {
  static std::map<int, Listener> all;
  return all;
}
std::unordered_map<std::string, std::string> &texts() {
  static std::unordered_map<std::string, std::string> all;
  return all;
}

json answerOf(const char *function, const char *answer) {
  json a = parse(answer ? answer : "");
  if (a.is_object() && a.contains("ok")) return std::move(a["ok"]);
  g_warning("%s: %s", function, text(a, "error", "no answer").c_str());
  return nullptr;
}

void onEvent(void *, const char *event) {
  auto e = std::make_shared<json>(parse(event));
  if (!e->is_object()) return;
  post([e] {
    const std::string name = text(*e, "name");
    // A listener may remove itself, or add others.
    std::vector<int> numbers;
    for (const auto &[number, l] : listeners())
      if (l.event == name) numbers.push_back(number);
    for (int n : numbers) {
      auto found = listeners().find(n);
      if (found == listeners().end()) continue;
      auto f = found->second.f;
      f(*e);
    }
  });
}
}  // namespace

json parse(const std::string &s) { return json::parse(s, nullptr, false, true).is_discarded() ? json() : json::parse(s); }

json callArray(const char *function, const json &arguments) {
  char *answer = rd_call(function, arguments.dump(-1, ' ', false, json::error_handler_t::replace).c_str());
  json a = answerOf(function, answer);
  rd_free(answer);
  return a;
}

void laterArray(const char *function, const json &arguments, std::function<void(json)> done) {
  struct Call {
    std::string function;
    std::function<void(json)> done;
  };
  rd_call_async(
      function, arguments.dump(-1, ' ', false, json::error_handler_t::replace).c_str(),
      [](void *owner, const char *answer) {
        std::unique_ptr<Call> c(static_cast<Call *>(owner));
        json a = answerOf(c->function.c_str(), answer);
        if (c->done) post([done = std::move(c->done), a = std::move(a)]() mutable { done(std::move(a)); });
      },
      new Call{function, std::move(done)});
}

void post(std::function<void()> f) {
  GSource *source = g_idle_source_new();
  g_source_set_priority(source, G_PRIORITY_DEFAULT);
  g_source_set_callback(
      source,
      [](gpointer f) -> gboolean {
        (*static_cast<std::function<void()> *>(f))();
        return G_SOURCE_REMOVE;
      },
      new std::function<void()>(std::move(f)), [](gpointer f) { delete static_cast<std::function<void()> *>(f); });
  g_source_attach(source, nullptr);
  g_source_unref(source);
}

void inThread(std::function<void()> f) { std::thread(std::move(f)).detach(); }

int listen(const std::string &event, std::function<void(const json &)> f) {
  static int last = 0;
  listeners()[++last] = {event, std::move(f)};
  return last;
}

void unlisten(int number) { listeners().erase(number); }

void startEvents(bool manager) {
  rd_listen("main", onEvent, nullptr);
  if (manager) rd_listen("cm", onEvent, nullptr);
}

std::string tr(const std::string &key) {
  if (key.empty()) return key;
  auto found = texts().find(key);
  if (found != texts().end()) return found->second;
  static std::string locale;
  if (locale.empty()) {
    const char *const *names = g_get_language_names();
    locale = names[0] ? names[0] : "en";
    if (locale == "C") locale = "en";
  }
  json a = call("translate", key, locale);
  std::string found_text = a.is_string() ? a.get<std::string>() : key;
  if (found_text == key) {
    const json chosen = call("main_get_local_option", "lang");
    const std::string lang = chosen.is_string() && !chosen.get_ref<const std::string &>().empty() ? chosen.get<std::string>() : locale;
    if (const std::string *own = ownText(key, lang.rfind("es", 0) == 0)) found_text = *own;
  }
  return texts()[key] = found_text;
}

void forgetTexts() { texts().clear(); }

std::string text(const json &object, const char *key, const std::string &fallback) {
  if (!object.is_object()) return fallback;
  auto found = object.find(key);
  if (found == object.end() || found->is_null()) return fallback;
  return found->is_string() ? found->get<std::string>() : found->dump();
}

int number(const json &object, const char *key, int fallback) {
  if (!object.is_object()) return fallback;
  auto found = object.find(key);
  if (found == object.end()) return fallback;
  if (found->is_number()) return static_cast<int>(found->get<double>());
  if (!found->is_string()) return fallback;
  const std::string &s = found->get_ref<const std::string &>();
  char *end = nullptr;
  const double v = g_ascii_strtod(s.c_str(), &end);
  return end == s.c_str() ? fallback : static_cast<int>(v);
}

bool isTrue(const json &object, const char *key) {
  const std::string v = text(object, key);
  return v == "true" || v == "Y" || v == "1";
}
}  // namespace core
