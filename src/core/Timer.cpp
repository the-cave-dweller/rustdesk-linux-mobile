#include "Timer.h"

#include <glib.h>

#include <utility>

namespace core {
void Timer::start(int ms, bool repeat, std::function<void()> f) {
  stop();
  struct Tick {
    Timer *timer;
    bool repeat;
    std::function<void()> f;
  };
  source_ = g_timeout_add_full(
      G_PRIORITY_DEFAULT, ms,
      [](gpointer p) -> gboolean {
        auto *t = static_cast<Tick *>(p);
        if (t->repeat) {
          // The function may stop this timer, which would free it while it runs.
          auto f = t->f;
          f();
          return G_SOURCE_CONTINUE;
        }
        t->timer->source_ = 0;
        auto f = std::move(t->f);
        f();
        return G_SOURCE_REMOVE;
      },
      new Tick{this, repeat, std::move(f)}, [](gpointer p) { delete static_cast<Tick *>(p); });
}

void Timer::once(int ms, std::function<void()> f) { start(ms, false, std::move(f)); }
void Timer::every(int ms, std::function<void()> f) { start(ms, true, std::move(f)); }
void Timer::stop() {
  if (!source_) return;
  const unsigned s = source_;
  source_ = 0;
  g_source_remove(s);
}
}  // namespace core
