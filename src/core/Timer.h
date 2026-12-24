#pragma once
#include <functional>

namespace core {
/// A timer of the main loop that stops with its owner.
class Timer {
 public:
  Timer() = default;
  ~Timer() { stop(); }
  Timer(const Timer &) = delete;
  Timer &operator=(const Timer &) = delete;
  /// Once, after so many milliseconds.
  void once(int ms, std::function<void()> f);
  /// Again and again until `stop`.
  void every(int ms, std::function<void()> f);
  void stop();
  bool running() const { return source_ != 0; }

 private:
  void start(int ms, bool repeat, std::function<void()> f);
  unsigned source_ = 0;
};
}  // namespace core
