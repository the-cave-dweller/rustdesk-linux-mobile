// Touches and canvas, without a screen: what each gesture sends to the remote.
#include <glib.h>

#include <cstdio>
#include <string>
#include <vector>

#include "Canvas.h"
#include "Gestures.h"

using core::Canvas;
using core::Gestures;
using core::Point;

static int failures = 0;
#define CHECK(condition)                                                      \
  do {                                                                        \
    if (!(condition)) {                                                       \
      ++failures;                                                             \
      std::printf("FAILED %s:%d: %s\n", __func__, __LINE__, #condition);      \
    }                                                                         \
  } while (0)

static void waitFor(int ms) {
  GMainLoop *loop = g_main_loop_new(nullptr, FALSE);
  g_timeout_add(ms, [](gpointer l) -> gboolean { g_main_loop_quit(static_cast<GMainLoop *>(l)); return G_SOURCE_REMOVE; }, loop);
  g_main_loop_run(loop);
  g_main_loop_unref(loop);
}

struct Remote : Gestures::Target {
  Canvas canvas;
  std::string log;
  int wheel_steps = 0;
  Remote() {
    canvas.setView(360, 600, 2);
    canvas.setDisplay({0, 0, 1920, 1080});
  }
  bool moveTo(Point p) override {
    const bool in = canvas.moveTo(p);
    if (in) log += "m";
    return in;
  }
  void press(Gestures::Button b, bool down) override { log += b == Gestures::Left ? (down ? "L" : "l") : (down ? "R" : "r"); }
  void push(double dx, double dy) override { canvas.push(dx, dy), log += "p"; }
  void drag(double dx, double dy) override { canvas.drag(dx, dy), log += "d"; }
  void pan(double dx, double dy) override { canvas.pan(dx, dy), log += "."; }
  void zoom(double f, Point p) override { canvas.zoom(f, p), log += "z"; }
  void wheel(int steps) override { wheel_steps += steps; }
};

static void tap(Gestures &g, Point p, long id = 1) { g.begin(id, p), g.end(id); }

static void touchMode() {
  Remote r;
  Gestures g(r);
  g.touch_mode = true;
  const auto picture = r.canvas.picture();
  const Point inside{180, picture.y + 50};

  tap(g, inside);
  CHECK(r.log == "mLl");
  CHECK(std::abs(r.canvas.pointer().x - 960) < 1);

  r.log.clear();
  tap(g, inside), tap(g, inside);  // a double click
  CHECK(r.log == "mLlmLl");

  r.log.clear();
  tap(g, {180, 5});  // above the picture
  CHECK(r.log.empty());

  r.log.clear();
  g.begin(1, inside);
  waitFor(560);
  g.update(1, {inside.x + 60, inside.y});
  g.end(1);
  CHECK(r.log == "mRr");  // a long press, and nothing after it

  r.log.clear();
  g.begin(1, inside);
  g.update(1, {inside.x + 4, inside.y});  // a finger is never quite still
  CHECK(r.log.empty());
  g.update(1, {inside.x + 40, inside.y});
  g.update(1, {inside.x + 60, inside.y + 10});
  g.end(1);
  CHECK(r.log == "mLddl");
  const Point p = r.canvas.pointerOnScreen();
  CHECK(std::abs(p.x - (inside.x + 60)) < 1.5 && std::abs(p.y - (inside.y + 10)) < 1.5);

  r.log.clear();  // to an Android device: held here is held there
  g.remote_touch = true;
  g.begin(1, inside);
  waitFor(200);
  CHECK(r.log == "mL");
  g.update(1, {inside.x + 30, inside.y});
  g.end(1);
  CHECK(r.log == "mLdl");
}

static void mouseMode() {
  Remote r;
  Gestures g(r);
  r.canvas.remoteMoved(960, 540);

  tap(g, {30, 30});
  CHECK(r.log == "L");  // still down, in case it becomes a drag
  waitFor(300);
  CHECK(r.log == "Ll");
  CHECK(r.canvas.pointer().x == 960);  // a tap does not move the pointer

  r.log.clear();
  tap(g, {30, 30}), tap(g, {31, 30});
  CHECK(r.log == "LlLl");
  waitFor(300);
  CHECK(r.log == "LlLl");

  r.log.clear();
  tap(g, {30, 30});
  g.begin(1, {32, 30});
  g.update(1, {60, 30});
  g.update(1, {80, 30});
  waitFor(300);
  CHECK(r.log == "Lp");  // dragging, with the button held all along
  g.end(1);
  CHECK(r.log == "Lpl");

  r.log.clear();
  g.begin(1, {100, 100});
  g.update(1, {130, 100});
  g.update(1, {150, 100});
  g.end(1);
  CHECK(r.log == "p");

  r.log.clear();
  g.begin(1, {100, 100}), g.begin(2, {160, 100});
  g.end(1), g.end(2);
  CHECK(r.log == "Rr");

  r.log.clear();
  g.begin(1, {100, 100});
  waitFor(560);
  g.end(1);
  CHECK(r.log == "Rr");
}

static void picture() {
  Remote r;
  Gestures g(r);
  g.touch_mode = true;
  const double fit = r.canvas.scale();
  CHECK(std::abs(fit - 360.0 / 1920) < 1e-9);

  // The point between the fingers stays under them while they part.
  g.begin(1, {150, 300}), g.begin(2, {210, 300});
  const Point under = r.canvas.toRemote({180, 300});
  for (int i = 1; i <= 20; ++i) g.update(1, {150.0 - i * 3, 300}), g.update(2, {210.0 + i * 3, 300});
  const Point after = r.canvas.toRemote({180, 300});
  CHECK(r.canvas.scale() > fit * 2);
  CHECK(std::abs(under.x - after.x) < 12 && std::abs(under.y - after.y) < 12);
  g.end(1);
  const double x = r.canvas.picture().x;
  g.update(2, {300, 300});  // the finger that stays does nothing
  g.end(2);
  CHECK(r.canvas.picture().x == x);
  CHECK(r.log.find('L') == std::string::npos);

  g.begin(1, {100, 300}), g.begin(2, {150, 300}), g.begin(3, {200, 300});
  for (int i = 1; i <= 10; ++i)
    for (long f = 1; f <= 3; ++f) g.update(f, {50.0 + 50 * f, 300.0 + 7 * i});
  g.cancel();
  CHECK(r.wheel_steps == 5);

  // A second finger ends the drag of the first one.
  r.log.clear();
  g.begin(1, {180, 300}), g.update(1, {200, 300}), g.begin(2, {100, 300});
  CHECK(r.log == "mLdl");
  g.cancel();
}

static void canvas() {
  Canvas c;
  Point sent;
  c.send_move = [&](double x, double y) { sent = {x, y}; };
  c.setView(360, 600, 2);
  c.setDisplay({1920, 0, 1920, 1080});  // a second screen, to the right
  CHECK(c.pointer().x == 1921);
  CHECK(c.moveTo({180, 300}));
  CHECK(std::abs(sent.x - (1920 + 960)) < 1 && std::abs(sent.y - 540) < 1);

  // At its real size it does not fit: the pointer drags the picture along, and
  // can reach every corner.
  c.setStyle("original");
  CHECK(c.scale() == 0.5);
  for (int i = 0; i < 400; ++i) c.push(-10, -10);
  CHECK(c.pointer().x == 1920 && c.pointer().y == 0);
  CHECK(c.picture().x == 0 && std::abs(c.picture().y - 30) < 1);  // 540 high in 600: in the middle
  for (int i = 0; i < 400; ++i) c.push(10, 10);
  CHECK(c.pointer().x == 3839 && c.pointer().y == 1079);
  CHECK(std::abs(c.picture().right() - 360) < 1);
  Point p = c.pointerOnScreen();
  CHECK(p.x >= 0 && p.x <= 360 && p.y >= 0 && p.y <= 600);

  // The keyboard takes half of the screen, and gives it back.
  c.setStyle("adaptive");
  const auto before = c.picture();
  c.keep();
  c.setView(360, 260, 2, 60);
  CHECK(c.picture().y >= 60 && c.picture().bottom() <= 320);
  c.setView(360, 600, 2);
  c.restore();
  CHECK(std::abs(c.picture().y - before.y) < 1e-6);
  CHECK(std::abs(c.scale() - 360.0 / 1920) < 1e-9);

  // Turned to landscape it fits by its height.
  c.setView(720, 330, 2);
  CHECK(std::abs(c.scale() - 330.0 / 1080) < 1e-9);

  c.locked = true;
  c.zoom(3, {100, 100}), c.pan(50, 50);
  CHECK(std::abs(c.scale() - 330.0 / 1080) < 1e-9);
}

int main() {
  touchMode();
  mouseMode();
  picture();
  canvas();
  std::printf(failures ? "%d failed\n" : "touch and canvas: ok\n", failures);
  return failures ? 1 : 0;
}
