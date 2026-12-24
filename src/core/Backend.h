// The way from the interface to the official core of RustDesk.
#pragma once
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>

#include "Timer.h"

namespace core {
using json = nlohmann::json;

/// Calls a function of the core and waits. Only for the ones that answer at
/// once: the rest would hold the interface, see `later`.
json callArray(const char *function, const json &arguments);
template <class... A> json call(const char *function, A &&...a) {
  json arguments = json::array();
  (arguments.push_back(json(std::forward<A>(a))), ...);
  return callArray(function, arguments);
}

/// Calls a function on another thread; `done` gets the answer in the main loop.
void laterArray(const char *function, const json &arguments, std::function<void(json)> done);
template <class... A> void later(std::function<void(json)> done, const char *function, A &&...a) {
  json arguments = json::array();
  (arguments.push_back(json(std::forward<A>(a))), ...);
  laterArray(function, arguments, std::move(done));
}

/// Runs something in the main loop, from any thread.
void post(std::function<void()> f);
/// Runs a slow piece of work on a thread of its own.
void inThread(std::function<void()> f);

/// Events of the core that belong to no session. Everything runs in the main
/// loop. Returns a number for `unlisten`.
int listen(const std::string &event, std::function<void(const json &)> f);
void unlisten(int number);
/// Opens the channels. `manager`: also answer as the connection manager.
void startEvents(bool manager);

/// A text of RustDesk in the language of the program: the ones of the Android app.
std::string tr(const std::string &key);
void forgetTexts();

/// The text of a JSON value whatever its type: events write numbers as text.
std::string text(const json &object, const char *key, const std::string &fallback = "");
int number(const json &object, const char *key, int fallback = 0);
bool isTrue(const json &object, const char *key);
/// Parses without throwing; null when it is not JSON.
json parse(const std::string &s);

/// Says whether an object is still there to a callback that comes late.
class Alive {
 public:
  Alive() : token_(std::make_shared<bool>(true)) {}
  Alive(const Alive &) : Alive() {}
  Alive &operator=(const Alive &) { return *this; }
  /// Wraps a function so that it does nothing once the owner is gone.
  template <class F> auto guard(F f) const {
    return [weak = std::weak_ptr<bool>(token_), f = std::move(f)](auto &&...a) mutable {
      if (weak.lock()) f(std::forward<decltype(a)>(a)...);
    };
  }

 private:
  std::shared_ptr<bool> token_;
};
}  // namespace core
