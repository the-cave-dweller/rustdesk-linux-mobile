// The remote screen, with the tools of the Android app around it.
#include <cmath>

#include "DroidVideo.h"
#include "Keyboard.h"
#include "Keys.h"
#include "rustdesk_core.h"

// The widget that draws the picture and the pointer. It takes the fingers as
// they come; what they mean is decided in core::Gestures.
struct RdScreen {
  GtkWidget parent;
  core::Session *session;
  GdkTexture *picture, *pointer;
  GBytes *pending;
  DroidVideo *video;
  std::shared_ptr<const void> *buffer;
  int target_width, source_width, source_height;
  bool video_checked, refresh_pending;
  int pending_width, pending_height;
  std::function<void(int width, int height)> *resized;
  bool hidden;
  bool busy;  // no picture yet
};
struct RdScreenClass {
  GtkWidgetClass parent;
};
G_DEFINE_TYPE(RdScreen, rd_screen, GTK_TYPE_WIDGET)

static double densityOf(GtkWidget *w) {
  GtkNative *n = gtk_widget_get_native(w);
  GdkSurface *s = n ? gtk_native_get_surface(n) : nullptr;
  return s ? gdk_surface_get_scale(s) : gtk_widget_get_scale_factor(w);
}

// The pointer of a system that has not said its shape yet.
static void drawArrow(GtkSnapshot *s, float x, float y) {
  static const float shape[][2] = {{0, 0}, {0, 16}, {4, 12.5f}, {6.5f, 18}, {9, 17}, {6.5f, 11.5f}, {11.5f, 11.5f}};
  GskPathBuilder *b = gsk_path_builder_new();
  gsk_path_builder_move_to(b, x, y);
  for (auto &p : shape) gsk_path_builder_line_to(b, x + p[0], y + p[1]);
  gsk_path_builder_close(b);
  GskPath *path = gsk_path_builder_free_to_path(b);
  const GdkRGBA black{0, 0, 0, 1}, white{1, 1, 1, 1};
  GskStroke *line = gsk_stroke_new(2);
  gtk_snapshot_append_stroke(s, path, line, &white);
  gtk_snapshot_append_fill(s, path, GSK_FILL_RULE_WINDING, &black);
  gsk_stroke_free(line);
  gsk_path_unref(path);
}

static GdkRGBA colourOf(uint32_t c) { return {float((c >> 16) & 0xff) / 255, float((c >> 8) & 0xff) / 255, float(c & 0xff) / 255, float(c >> 24) / 255}; }

static void drawFigures(GtkSnapshot *s, const std::vector<core::Figure> &figures) {
  using Step = core::Figure::Step;
  for (const core::Figure &f : figures) {
    GskPathBuilder *b = gsk_path_builder_new();
    for (const Step &t : f.steps) {
      switch (t.kind) {
        case Step::Move: gsk_path_builder_move_to(b, float(t.a.x), float(t.a.y)); break;
        case Step::Line: gsk_path_builder_line_to(b, float(t.a.x), float(t.a.y)); break;
        case Step::Curve: gsk_path_builder_cubic_to(b, float(t.a.x), float(t.a.y), float(t.b.x), float(t.b.y), float(t.c.x), float(t.c.y)); break;
        case Step::Close: gsk_path_builder_close(b); break;
      }
    }
    GskPath *path = gsk_path_builder_free_to_path(b);
    const GdkRGBA fill = colourOf(f.fill), line = colourOf(f.line);
    if (f.fill) gtk_snapshot_append_fill(s, path, GSK_FILL_RULE_WINDING, &fill);
    if (f.line) {
      GskStroke *stroke = gsk_stroke_new(float(f.width));
      gsk_stroke_set_line_cap(stroke, GSK_LINE_CAP_ROUND), gsk_stroke_set_line_join(stroke, GSK_LINE_JOIN_ROUND);
      gtk_snapshot_append_stroke(s, path, stroke, &line);
      gsk_stroke_free(stroke);
    }
    gsk_path_unref(path);
  }
}

static void rd_screen_target(GtkWidget *w) {
  auto *me = reinterpret_cast<RdScreen *>(w);
  if (!me->session || me->session->over() || !gtk_widget_get_mapped(w)) return;
  if (!me->video_checked) {
    me->video_checked = true;
    me->video = DroidVideo::create(w);
  }
  const double width = me->session->canvas.picture().w;
  const int target = int(std::clamp(std::ceil((width > 1 ? width : gtk_widget_get_width(w)) *
                                          densityOf(w)), 1.0, 65536.0));
  if (me->target_width == target) return;
  const auto egl = me->video ? me->video->display() : 0;
  if (!rd_video_target(me->session->uuid().c_str(), target, egl)) return;
  me->target_width = target;
  // A stationary desktop may have no more frames pending after a zoom.
  if (me->picture && !me->refresh_pending && me->source_width > 0 &&
      gdk_texture_get_width(me->picture) < me->source_width /
          videoDivisor(me->source_width, me->source_height, target)) {
    me->refresh_pending = true;
    me->session->refreshPicture();
  }
}

static void rd_screen_visibility(GtkWidget *w) {
  auto *me = reinterpret_cast<RdScreen *>(w);
  if (!me->session || me->session->over()) return;
  auto *native = gtk_widget_get_native(w);
  auto *surface = native ? gtk_native_get_surface(native) : nullptr;
  bool hidden = !gtk_widget_get_mapped(w);
  if (GDK_IS_TOPLEVEL(surface)) {
    auto state = gdk_toplevel_get_state(GDK_TOPLEVEL(surface));
    hidden |= (state & (GDK_TOPLEVEL_STATE_MINIMIZED | GDK_TOPLEVEL_STATE_SUSPENDED)) != 0;
  }
  if (hidden != me->hidden && rd_view_hidden(me->session->uuid().c_str(), hidden)) {
    me->hidden = hidden;
    if (!hidden) gtk_widget_queue_draw(w);
  }
}

static void rd_screen_state(GObject *, GParamSpec *, gpointer data) {
  rd_screen_visibility(GTK_WIDGET(data));
}

static void rd_screen_map(GtkWidget *w) {
  GTK_WIDGET_CLASS(rd_screen_parent_class)->map(w);
  auto *surface = gtk_native_get_surface(gtk_widget_get_native(w));
  if (GDK_IS_TOPLEVEL(surface))
    g_signal_connect_object(surface, "notify::state", G_CALLBACK(rd_screen_state), w, G_CONNECT_DEFAULT);
  rd_screen_visibility(w);
  rd_screen_target(w);
}

static void rd_screen_unmap(GtkWidget *w) {
  auto *native = gtk_widget_get_native(w);
  auto *surface = native ? gtk_native_get_surface(native) : nullptr;
  if (surface) g_signal_handlers_disconnect_by_func(surface, (gpointer)rd_screen_state, w);
  GTK_WIDGET_CLASS(rd_screen_parent_class)->unmap(w);
  rd_screen_visibility(w);
}

static void rd_screen_snapshot(GtkWidget *w, GtkSnapshot *s) {
  auto *me = reinterpret_cast<RdScreen *>(w);
  const float width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
  const graphene_rect_t all = GRAPHENE_RECT_INIT(0, 0, width, height);
  const GdkRGBA black{0, 0, 0, 1};
  gtk_snapshot_append_color(s, &black, &all);
  // Coalesce updates before a paint. Hidden windows keep only the newest
  // pixels and do not allocate a texture for every decoded picture.
  if (!me->session) return;
  rd_screen_target(w);
  if (me->buffer) {
    const int div = videoDivisor(me->pending_width, me->pending_height, me->target_width);
    auto *texture = me->video ? me->video->draw(me->buffer->get(), me->pending_width / div,
                                               me->pending_height / div) : nullptr;
    delete me->buffer;
    me->buffer = nullptr;
    if (texture) {
      g_clear_object(&me->picture);
      me->picture = texture;
      me->source_width = me->pending_width;
      me->source_height = me->pending_height;
      me->refresh_pending = false;
    } else if (me->video) {
      g_warning("Native video import failed, requesting a memory frame");
      delete me->video;
      me->video = nullptr;
      rd_video_target(me->session->uuid().c_str(), me->target_width, 0);
      me->session->refreshPicture();
    }
  } else if (me->pending) {
    me->refresh_pending = false;
    g_clear_object(&me->picture);
    me->picture = gdk_memory_texture_new(me->pending_width, me->pending_height,
        GDK_MEMORY_R8G8B8X8, me->pending, size_t(me->pending_width) * 4);
    g_clear_pointer(&me->pending, g_bytes_unref);
  }
  if (!me->picture) return;
  gtk_snapshot_push_clip(s, &all);
  const core::Rect at = me->session->canvas.picture();
  const graphene_rect_t place = GRAPHENE_RECT_INIT(float(at.x), float(at.y), float(at.w), float(at.h));
  // Mipmaps only where a pixel of ours is more than two of theirs.
  const double real = at.w * densityOf(w) / std::max(1, gdk_texture_get_width(me->picture));
  gtk_snapshot_append_scaled_texture(s, me->picture, real < 0.5 ? GSK_SCALING_FILTER_TRILINEAR : real > 3 ? GSK_SCALING_FILTER_NEAREST : GSK_SCALING_FILTER_LINEAR, &place);
  const core::Drawing mouse = me->session->mouse.drawing();
  auto pointer = [me, s](core::Point p, double scale) {
    const core::Shape *shape = me->session->shape();
    if (shape && me->pointer) {
      // Never smaller than a pointer that can be seen.
      scale = std::max(scale, 12.0 / std::max({1, shape->width, shape->height}));
      const graphene_rect_t box = GRAPHENE_RECT_INIT(float(p.x - shape->hot_x * scale), float(p.y - shape->hot_y * scale),
                                                     float(shape->width * scale), float(shape->height * scale));
      gtk_snapshot_append_scaled_texture(s, me->pointer, GSK_SCALING_FILTER_LINEAR, &box);
    } else {
      drawArrow(s, float(p.x), float(p.y));
    }
  };
  if (!me->session->pointerHidden() && me->session->target().kind == core::Kind::Desktop) {
    const core::Point p = me->session->canvas.pointerOnScreen();
    // The virtual mouse has it at its tip already.
    if (!mouse.pointer || std::hypot(p.x - mouse.tip.x, p.y - mouse.tip.y) > 3) pointer(p, me->session->canvas.scale());
  }
  drawFigures(s, mouse.figures);
  if (mouse.pointer) pointer(mouse.tip, mouse.scale);
  gtk_snapshot_pop(s);
}

static void rd_screen_size_allocate(GtkWidget *w, int width, int height, int) {
  auto *me = reinterpret_cast<RdScreen *>(w);
  if (me->resized) (*me->resized)(width, height);
}
static void rd_screen_dispose(GObject *o) {
  auto *me = reinterpret_cast<RdScreen *>(o);
  g_clear_object(&me->picture);
  g_clear_pointer(&me->pending, g_bytes_unref);
  g_clear_object(&me->pointer);
  delete me->buffer, me->buffer = nullptr;
  delete me->video, me->video = nullptr;
  delete me->resized, me->resized = nullptr;
  me->session = nullptr;
  G_OBJECT_CLASS(rd_screen_parent_class)->dispose(o);
}
static void rd_screen_class_init(RdScreenClass *c) {
  G_OBJECT_CLASS(c)->dispose = rd_screen_dispose;
  GTK_WIDGET_CLASS(c)->map = rd_screen_map;
  GTK_WIDGET_CLASS(c)->unmap = rd_screen_unmap;
  GTK_WIDGET_CLASS(c)->snapshot = rd_screen_snapshot;
  GTK_WIDGET_CLASS(c)->size_allocate = rd_screen_size_allocate;
  gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(c), GTK_ACCESSIBLE_ROLE_IMG);
}
static void rd_screen_init(RdScreen *) {}

namespace gtk {
namespace {
using core::Session;

class RemotePage : public Page, public core::SessionView {
 public:
  RemotePage(Window &w, std::shared_ptr<Session> session);
  ~RemotePage() override;

  void frame(GBytes *rgba, int width, int height) override;
  bool nativeFrame(std::shared_ptr<const void> buffer, int width, int height) override;
  void canvasChanged() override { gtk_widget_queue_draw(screen_); }
  void pointerChanged() override;
  void changed() override;
  void closed() override;
  void toggleChat() override {
    if (chat_) {
      adw_dialog_close(chat_);
    } else {
      openChat();
    }
  }

 private:
  RdScreen *drawn() { return reinterpret_cast<RdScreen *>(screen_); }
  void buildKeys();
  void buildBar();
  void buildHelp();
  void place();
  void refreshKeys();
  void typing(bool on);
  void openChat();
  bool event(GdkEvent *e);

  Window &window_;
  std::shared_ptr<Session> session_;
  GtkWidget *screen_, *over_, *keys_, *bar_, *help_, *fab_, *quality_, *root_;
  GtkWidget *ctrl_ = nullptr, *alt_ = nullptr, *shift_ = nullptr, *command_ = nullptr, *fn_ = nullptr, *pin_ = nullptr, *more_ = nullptr;
  std::vector<GtkWidget *> extra_keys_;  // of the rows below the first
  std::string extra_shown_;
  GtkWidget *b_keyboard_ = nullptr, *b_touch_ = nullptr, *b_chat_ = nullptr, *b_collapse_ = nullptr, *b_options_ = nullptr;
  std::unique_ptr<Keyboard> keyboard_;
  bool shows_bar_ = true, shows_help_ = false, shows_fn_ = false, shows_more_ = true, pinned_ = false;
  bool over_keyboard_ = false, was_full_ = false, over_done_ = false, started_ = false;
  AdwDialog *chat_ = nullptr;
  int chat_listener_ = 0;
  double scroll_ = 0, scroll_x_ = 0;
  guint buttons_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

RemotePage::RemotePage(Window &w, std::shared_ptr<Session> session) : window_(w), session_(std::move(session)) {
  screen_ = GTK_WIDGET(g_object_new(rd_screen_get_type(), nullptr));
  drawn()->session = session_.get();
  drawn()->resized = new std::function<void(int, int)>([this](int, int) { place(); });
  gtk_widget_set_hexpand(screen_, TRUE), gtk_widget_set_vexpand(screen_, TRUE);
  gtk_widget_set_focusable(screen_, TRUE);
  gtk_widget_set_overflow(screen_, GTK_OVERFLOW_HIDDEN);
  gtk_accessible_update_property(GTK_ACCESSIBLE(screen_), GTK_ACCESSIBLE_PROPERTY_LABEL, session_->title().c_str(), -1);

  over_ = gtk_overlay_new();
  gtk_overlay_set_child(GTK_OVERLAY(over_), screen_);
  buildKeys();
  gtk_overlay_add_overlay(GTK_OVERLAY(over_), keys_);

  quality_ = gtk_label_new("");
  css(quality_, "rd-quality");
  gtk_widget_set_halign(quality_, GTK_ALIGN_END), gtk_widget_set_valign(quality_, GTK_ALIGN_START);
  gtk_widget_set_can_target(quality_, FALSE);
  gtk_overlay_add_overlay(GTK_OVERLAY(over_), quality_);

  fab_ = iconButton("expand_less", tr("Show Toolbar"), [this] {
    if (over_keyboard_) {
      typing(false);
    } else if (shows_help_) {
      shows_help_ = false;
    } else {
      shows_bar_ = !shows_bar_;
    }
    changed();
  });
  css(fab_, "rd-fab"), css(fab_, "flat", false);
  gtk_widget_set_focus_on_click(fab_, FALSE);
  gtk_widget_set_halign(fab_, GTK_ALIGN_END), gtk_widget_set_valign(fab_, GTK_ALIGN_END);
  gtk_overlay_add_overlay(GTK_OVERLAY(over_), fab_);

  buildBar();
  help_ = adw_bin_new();
  css(help_, "rd-help");
  root_ = box(GTK_ORIENTATION_VERTICAL);
  css(root_, "rd-remote");
  add(root_, over_), add(root_, help_), add(root_, bar_);

  // Fingers, mouse and wheel, before anyone gives them a meaning.
  GtkEventController *raw = gtk_event_controller_legacy_new();
  g_signal_connect(raw, "event", G_CALLBACK(+[](GtkEventController *, GdkEvent *e, RemotePage *p) -> gboolean { return p->event(e); }), this);
  gtk_widget_add_controller(screen_, raw);

  keyboard_ = std::make_unique<Keyboard>(screen_, GTK_INPUT_PURPOSE_FREE_FORM, Keyboard::Actions{
      [this](const std::string &t) { session_->type(t), refreshKeys(); },
      [this](const std::string &name) {
        const std::string k = core::sessionKey(name);
        if (!k.empty()) session_->key(k);
      },
      [this](guint, guint code, GdkModifierType state, bool down) {
        if (!session_->mayControl()) return false;
        GdkSeat *seat = gdk_display_get_default_seat(gtk_widget_get_display(screen_));
        GdkDevice *d = seat ? gdk_seat_get_keyboard(seat) : nullptr;
        session_->physicalKey(int(code), down, state & GDK_LOCK_MASK, d && gdk_device_get_num_lock_state(d));
        return true;
      }});
  GtkEventController *focus = gtk_event_controller_focus_new();
  on(focus, "enter", [this] { session_->focus(true); });
  on(focus, "leave", [this] { session_->focus(false); });
  gtk_widget_add_controller(screen_, focus);

  page = adw_navigation_page_new(root_, session_->title().c_str());
  // Leaving asks first, as the X does.
  adw_navigation_page_set_can_pop(page, FALSE);
  on(page, "shown", [this] {
    was_full_ = gtk_window_is_fullscreen(GTK_WINDOW(window_.window()));
    // A phone shows every window at its largest.
    if (gtk_window_is_maximized(GTK_WINDOW(window_.window()))) window_.fullscreen(true);
    gtk_widget_grab_focus(screen_);
  });
  chat_listener_ = session_->chat.changed.connect([this] {
    if (!chat_ && session_->chat.unread) window_.toast(session_->chat.messages.back().text);
    changed();
  });

  session_->setView(this);
  changed();
  core::post([s = session_, this, alive = alive_] {
    s->start();
    if (*alive) rd_screen_target(screen_);
  });
}

RemotePage::~RemotePage() {
  *alive_ = false;
  session_->chat.changed.disconnect(chat_listener_);
  session_->setView(nullptr);
  if (chat_) adw_dialog_force_close(chat_);
  if (GTK_IS_WIDGET(screen_)) drawn()->session = nullptr;
}

void RemotePage::closed() {
  if (over_done_) return;
  over_done_ = true;
  drawn()->session = nullptr;
  if (!was_full_) window_.fullscreen(false);
  keyboard_->show(false);
  if (chat_) adw_dialog_force_close(chat_);
  window_.pop();
}

// The picture -----------------------------------------------------------------

bool RemotePage::nativeFrame(std::shared_ptr<const void> buffer, int width, int height) {
  auto *screen = drawn();
  if (!screen->video) return false;
  g_clear_pointer(&screen->pending, g_bytes_unref);
  if (!screen->buffer) screen->buffer = new std::shared_ptr<const void>;
  *screen->buffer = std::move(buffer);
  screen->pending_width = width;
  screen->pending_height = height;
  rd_screen_visibility(screen_);
  if (!screen->hidden) gtk_widget_queue_draw(screen_);
  return true;
}

void RemotePage::frame(GBytes *rgba, int width, int height) {
  auto *screen = drawn();
  delete screen->buffer, screen->buffer = nullptr;
  const auto &peer = session_->peer();
  if (size_t(peer.current) < peer.displays.size()) {
    screen->source_width = peer.displays[peer.current].width;
    screen->source_height = peer.displays[peer.current].height;
  }
  g_clear_pointer(&screen->pending, g_bytes_unref);
  screen->pending = g_bytes_ref(rgba);
  screen->pending_width = width;
  screen->pending_height = height;
  // The first map may precede registration of the session in the core.
  rd_screen_visibility(screen_);
  if (!screen->hidden) gtk_widget_queue_draw(screen_);
}

void RemotePage::pointerChanged() {
  g_clear_object(&drawn()->pointer);
  if (const core::Shape *s = session_->shape(); s && s->width > 0 && s->height > 0) {
    GBytes *b = g_bytes_new(s->rgba.data(), s->rgba.size());
    drawn()->pointer = gdk_memory_texture_new(s->width, s->height, GDK_MEMORY_R8G8B8A8, b, size_t(s->width) * 4);
    g_bytes_unref(b);
  }
  gtk_widget_queue_draw(screen_);
}

void RemotePage::place() {
  const double w = gtk_widget_get_width(screen_), h = gtk_widget_get_height(screen_);
  if (w < 1 || h < 1) return;
  // What the keys are going to cover, as they may not have their place yet.
  int top = 0;
  if (gtk_widget_get_visible(keys_)) gtk_widget_measure(keys_, GTK_ORIENTATION_VERTICAL, int(w), nullptr, &top, nullptr, nullptr);
  session_->canvas.setView(w, std::max(40.0, h - top), densityOf(screen_), top);
  session_->mouse.setView(w, h);
}

// Fingers and mouse -------------------------------------------------------------

bool RemotePage::event(GdkEvent *e) {
  const GdkEventType type = gdk_event_get_event_type(e);
  // From the window to the widget.
  auto here = [&](core::Point &p) {
    double x, y, sx, sy;
    if (!gdk_event_get_position(e, &x, &y)) return false;
    GtkNative *native = gtk_widget_get_native(screen_);
    gtk_native_get_surface_transform(native, &sx, &sy);
    const graphene_point_t from = GRAPHENE_POINT_INIT(float(x - sx), float(y - sy));
    graphene_point_t to;
    if (!gtk_widget_compute_point(GTK_WIDGET(native), screen_, &from, &to)) return false;
    p = {to.x, to.y};
    return true;
  };
  static const bool mouse_is_finger = g_getenv("RUSTDESK_MOBILE_MOUSE_AS_FINGER") != nullptr;
  core::Point p;
  const long finger = long(reinterpret_cast<intptr_t>(gdk_event_get_event_sequence(e)));
  switch (type) {
    case GDK_TOUCH_BEGIN:
      gtk_widget_grab_focus(screen_);
      if (here(p)) session_->fingerDown(finger, p);
      return true;
    case GDK_TOUCH_UPDATE:
      if (here(p)) session_->fingerMoved(finger, p);
      return true;
    case GDK_TOUCH_END:
      session_->fingerUp(finger);
      return true;
    case GDK_TOUCH_CANCEL:
      session_->fingersGone();
      return true;
    case GDK_MOTION_NOTIFY:
      if (!here(p)) return false;
      if (mouse_is_finger) {
        if (buttons_) session_->fingerMoved(0, p);
      } else {
        session_->hover(p);
      }
      return true;
    case GDK_BUTTON_PRESS:
    case GDK_BUTTON_RELEASE: {
      const guint n = gdk_button_event_get_button(e);
      const bool down = type == GDK_BUTTON_PRESS;
      if (down) gtk_widget_grab_focus(screen_);
      if (mouse_is_finger) {
        buttons_ = down;
        if (down && here(p)) session_->fingerDown(0, p);
        if (!down) session_->fingerUp(0);
        return true;
      }
      const char *name = n == 1 ? "left" : n == 2 ? "wheel" : n == 3 ? "right" : n == 8 ? "back" : n == 9 ? "forward" : nullptr;
      if (name) session_->button(name, down);
      return name != nullptr;
    }
    case GDK_SCROLL: {
      double dx = 0, dy = 0;
      switch (gdk_scroll_event_get_direction(e)) {
        case GDK_SCROLL_UP: dy = -1; break;
        case GDK_SCROLL_DOWN: dy = 1; break;
        case GDK_SCROLL_LEFT: dx = -1; break;
        case GDK_SCROLL_RIGHT: dx = 1; break;
        default: gdk_scroll_event_get_deltas(e, &dx, &dy);
      }
      scroll_ += dy, scroll_x_ += dx;
      const int y = int(std::trunc(scroll_)), x = int(std::trunc(scroll_x_));
      scroll_ -= y, scroll_x_ -= x;
      if (x || y) session_->wheel(-x, -y);
      return true;
    }
    default:
      return false;
  }
}

// The keys above ---------------------------------------------------------------

void RemotePage::buildKeys() {
  keys_ = wrapBox(4);
  css(keys_, "rd-keys");
  gtk_widget_set_valign(keys_, GTK_ALIGN_START);
  auto key = [this](const std::string &text, const char *pic, std::function<void()> run) {
    GtkWidget *b = keyButton(text, pic, std::move(run));
    add(keys_, b);
    return b;
  };
  auto modifier = [&](const char *name, bool Session::*which) {
    return key(name, nullptr, [this, which] { (*session_).*which = !((*session_).*which), refreshKeys(); });
  };
  ctrl_ = modifier("Ctrl", &Session::ctrl), alt_ = modifier("Alt", &Session::alt);
  shift_ = modifier("Shift", &Session::shift), command_ = modifier("Win", &Session::command);
  fn_ = key("Fn", nullptr, [this] {
    shows_fn_ = !shows_fn_;
    if (shows_fn_) shows_more_ = false;
    refreshKeys();
  });
  pin_ = key(tr("Pin Toolbar"), "pin", [this] { pinned_ = !pinned_, changed(); });
  more_ = key("...", nullptr, [this] {
    shows_more_ = !shows_more_;
    if (shows_more_) shows_fn_ = false;
    refreshKeys();
  });
}

void RemotePage::refreshKeys() {
  const core::Peer &peer = session_->peer();
  const std::string now = peer.platform + (shows_fn_ ? "f" : shows_more_ ? "m" : "");
  if (now != extra_shown_) {
    extra_shown_ = now;
    gtk_label_set_text(GTK_LABEL(gtk_button_get_child(GTK_BUTTON(command_))), peer.mac() ? "Cmd" : "Win");
    for (GtkWidget *w : extra_keys_) gtk_box_remove(GTK_BOX(keys_), w);
    extra_keys_.clear();
    auto put = [this](GtkWidget *w) { add(keys_, w), extra_keys_.push_back(w); };
    for (const core::KeyCap &k : shows_fn_ ? core::functionKeys() : shows_more_ ? core::moreKeys(peer.mac(), peer.windows() || peer.linux_()) : std::vector<core::KeyCap>()) {
      if (k.line) put(box(GTK_ORIENTATION_HORIZONTAL));
      put(keyButton(k.text, k.icon.empty() ? nullptr : k.icon.c_str(), [this, k] {
        if (k.combined) session_->combine(k.key);
        else session_->key(k.key);
      }));
    }
  }
  css(ctrl_, "on", session_->ctrl), css(alt_, "on", session_->alt), css(shift_, "on", session_->shift);
  css(command_, "on", session_->command), css(fn_, "on", shows_fn_), css(pin_, "on", pinned_), css(more_, "on", shows_more_);
  const bool held = session_->ctrl || session_->alt || session_->shift || session_->command;
  gtk_widget_set_visible(keys_, peer.known && session_->mayControl() && (pinned_ || held || over_keyboard_ || shows_help_));
  place();
}

void RemotePage::typing(bool on) {
  if (on) {
    session_->beforeTyping([this] {
      session_->canvas.keep();
      over_keyboard_ = true, shows_help_ = false;
      // The keyboard of the phone does not make room for itself over a window
      // that takes the whole screen.
      if (gtk_window_is_fullscreen(GTK_WINDOW(window_.window())) && !was_full_) window_.fullscreen(false);
      keyboard_->show(true);
      changed();
    });
    return;
  }
  over_keyboard_ = false;
  keyboard_->show(false);
  if (gtk_window_is_maximized(GTK_WINDOW(window_.window()))) window_.fullscreen(true);
  session_->canvas.restore();
  changed();
}

// The bar below ------------------------------------------------------------------

void RemotePage::buildBar() {
  bar_ = box(GTK_ORIENTATION_HORIZONTAL);
  css(bar_, "rd-toolbar");
  auto button = [this](const char *pic, const std::string &text, std::function<void()> run) {
    GtkWidget *b = iconButton(pic, text, std::move(run));
    gtk_widget_set_focus_on_click(b, FALSE);
    add(bar_, b);
    return b;
  };
  button("close", tr("Disconnect"), [this] { session_->askClose(); });
  b_options_ = button("tv", tr("Display Settings"), [this] { session_->showDisplayOptions(); });
  b_keyboard_ = button("keyboard", tr("Keyboard Settings"), [this] { typing(true); });
  b_touch_ = button("mouse", tr("Mouse mode"), [this] { shows_help_ = !shows_help_, changed(); });
  b_chat_ = iconButton("chat", tr("Chat"), [this] {
    core::Menu m{{tr("Text chat"), "message", [this, a = std::weak_ptr<bool>(alive_)] {
      if (a.lock()) openChat();
    }}};
    for (auto &i : session_->chatMenu()) m.push_back(i);
    popMenu(b_chat_, m, GTK_POS_TOP);
  });
  gtk_widget_set_focus_on_click(b_chat_, FALSE);
  add(bar_, b_chat_);
  GtkWidget *more = menuButton("more", tr("More"), [this] { return session_->actions(); }, GTK_POS_TOP);
  gtk_widget_set_focus_on_click(more, FALSE);
  add(bar_, more);
  GtkWidget *gap = box(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_hexpand(gap, TRUE);
  add(bar_, gap);
  b_collapse_ = button("expand_more", tr("Hide Toolbar"), [this] { shows_bar_ = false, changed(); });
}

void RemotePage::buildHelp() {
  const bool touch = session_->touchMode();
  GtkWidget *all = box(GTK_ORIENTATION_VERTICAL, 16);
  css(all, "rd-help-inside");
  GtkWidget *modes = box(GTK_ORIENTATION_HORIZONTAL);
  css(modes, "linked");
  gtk_widget_set_halign(modes, GTK_ALIGN_CENTER);
  GtkWidget *first = nullptr;
  for (bool t : {false, true}) {
    GtkWidget *b = gtk_toggle_button_new(), *in = box(GTK_ORIENTATION_HORIZONTAL, 8);
    add(in, icon(t ? "touch" : "mouse", 18)), add(in, gtk_label_new(tr(t ? "Touch mode" : "Mouse mode").c_str()));
    gtk_button_set_child(GTK_BUTTON(b), in);
    css(b, "rd-mode");
    if (first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(first));
    else first = b;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), t == touch);
    on(b, "toggled", [this, b, t] {
      if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)) && t != session_->touchMode())
        core::post([this, t, a = std::weak_ptr<bool>(alive_)] {
          if (!a.lock()) return;
          session_->setTouchMode(t);
          adw_bin_set_child(ADW_BIN(help_), nullptr);
          changed();
        });
    });
    add(modes, b);
  }
  add(all, modes);

  // The mouse over the picture.
  core::VirtualMouse &mouse = session_->mouse;
  auto again = [this] {
    core::post([this, a = std::weak_ptr<bool>(alive_)] {
      if (a.lock()) adw_bin_set_child(ADW_BIN(help_), nullptr), changed();
    });
  };
  GtkWidget *options = box(GTK_ORIENTATION_VERTICAL, 2);
  auto check = [&](const std::string &text, bool now, int inside, std::function<void(bool)> run) {
    GtkWidget *c = gtk_check_button_new_with_label(text.c_str());
    gtk_check_button_set_active(GTK_CHECK_BUTTON(c), now);
    gtk_widget_set_margin_start(c, inside * 24);
    gtk_widget_set_halign(c, GTK_ALIGN_START);
    on(c, "toggled", [c, run = std::move(run), again] { run(gtk_check_button_get_active(GTK_CHECK_BUTTON(c))), again(); });
    add(options, c);
  };
  check(tr("Show virtual mouse"), mouse.on(), 0, [&mouse](bool on) { mouse.setOn(on), mouse.relative = mouse.relative && on; });
  if (mouse.on() && touch) {
    GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(line, 24);
    GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, mouse.kLeast, mouse.kMost, 0.1);
    gtk_range_set_value(GTK_RANGE(scale), mouse.size());
    gtk_widget_set_hexpand(scale, TRUE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(scale), GTK_ACCESSIBLE_PROPERTY_LABEL, tr("Virtual mouse size").c_str(), -1);
    on(scale, "value-changed", [scale, &mouse] { mouse.setSize(gtk_range_get_value(GTK_RANGE(scale))); });
    GtkWidget *title = label(tr("Virtual mouse size"));
    gtk_widget_set_margin_start(title, 24);
    add(options, title);
    add(line, label(tr("Small"), "dim-label")), add(line, scale), add(line, label(tr("Large"), "dim-label"));
    add(options, line);
  }
  if (mouse.on() && !touch) {
    check(tr("Show virtual joystick"), mouse.stick(), 1, [&mouse](bool on) { mouse.setStick(on), mouse.relative = mouse.relative && on; });
    if (mouse.stick() && session_->relativeMouse()) check(tr("Relative mouse mode"), mouse.relative, 2, [&mouse](bool on) { mouse.relative = on; });
  }
  add(all, options);

  const struct {
    const char *pic, *gesture, *meaning;
  } infos[] = {{"gesture_tap", "One-Finger Tap", "Left Mouse"},
               {"gesture_hold", "One-Long Tap", "Right Mouse"},
               {"gesture_drag", touch ? "One-Finger Move" : "Double Tap & Move", "Mouse Drag"},
               {"gesture_wheel", "Three-Finger vertically", "Mouse Wheel"},
               {"gesture_pan", "Two-Finger Move", "Canvas Move"},
               {"gesture_zoom", "Pinch to Zoom", "Canvas Zoom"}};
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 18), gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
  int n = 0;
  for (auto &i : infos) {
    GtkWidget *c = box(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *pic = icon(i.pic, 34);
    css(pic, "accent");
    add(c, pic);
    for (const char *t : {i.gesture, i.meaning}) {
      GtkWidget *l = label(tr(t), t == i.gesture ? "rd-gesture" : "rd-meaning", true);
      gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER), gtk_label_set_xalign(GTK_LABEL(l), 0.5);
      gtk_label_set_width_chars(GTK_LABEL(l), 8), gtk_label_set_max_width_chars(GTK_LABEL(l), 14);
      add(c, l);
    }
    gtk_grid_attach(GTK_GRID(grid), c, n % 3, n / 3, 1, 1), ++n;
  }
  add(all, grid);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 330);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), all);
  adw_bin_set_child(ADW_BIN(help_), scroll);
}

void RemotePage::openChat() {
  if (chat_) return;
  chat_ = adw_dialog_new();
  adw_dialog_set_title(chat_, session_->title().c_str());
  adw_dialog_set_content_width(chat_, 400), adw_dialog_set_content_height(chat_, 420);
  GtkWidget *bars = adw_toolbar_view_new();
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), adw_header_bar_new());
  GtkWidget *view = chatView(session_->chat, [s = session_](const std::string &t) { s->say(t); }, [this, a = std::weak_ptr<bool>(alive_)] {
    if (a.lock()) changed();
  });
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), view);
  adw_dialog_set_child(chat_, bars);
  adw_dialog_set_focus(chat_, GTK_WIDGET(g_object_get_data(G_OBJECT(view), "entry")));
  g_signal_connect(chat_, "closed", G_CALLBACK(+[](AdwDialog *, RemotePage *p) { p->chat_ = nullptr; p->changed(); }), this);
  // The keyboard of the phone writes in the chat now.
  if (over_keyboard_) typing(false);
  if (gtk_window_is_fullscreen(GTK_WINDOW(window_.window())) && !was_full_) window_.fullscreen(false);
  adw_dialog_present(chat_, window_.window());
}

void RemotePage::changed() {
  if (over_done_) return;
  const core::Peer &peer = session_->peer();
  const bool controls = session_->mayControl();
  if (peer.known && !started_) {
    started_ = true;
    gtk_widget_grab_focus(screen_);  // for a real keyboard, after the password
  }
  if (over_keyboard_ && !controls && peer.known) {
    over_keyboard_ = false;
    keyboard_->show(false);
  }
  if (shows_help_ && !gtk_widget_get_visible(help_)) buildHelp();
  if (shows_help_ && !adw_bin_get_child(ADW_BIN(help_))) buildHelp();
  gtk_widget_set_visible(help_, shows_help_);
  gtk_widget_set_visible(bar_, !shows_help_ && shows_bar_ && !over_keyboard_ && peer.known);
  gtk_widget_set_visible(fab_, peer.known && (!shows_bar_ || over_keyboard_ || shows_help_));
  gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_child(GTK_BUTTON(fab_))), iconName(over_keyboard_ || shows_help_ ? "expand_more" : "expand_less").c_str());
  gtk_widget_set_visible(b_keyboard_, controls);
  gtk_widget_set_visible(b_touch_, controls && !peer.android());
  gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_child(GTK_BUTTON(b_touch_))), iconName(session_->touchMode() ? "touch" : "mouse").c_str());
  gtk_widget_set_sensitive(b_collapse_, !session_->waitingForPicture());
  const bool calling = session_->voice != Session::Voice::None;
  gtk_image_set_from_icon_name(GTK_IMAGE(gtk_button_get_child(GTK_BUTTON(b_chat_))), iconName(calling ? "voice" : "chat").c_str());
  css(b_chat_, "rd-unread", session_->chat.unread > 0);

  const std::string quality = session_->qualityText();
  gtk_label_set_text(GTK_LABEL(quality_), quality.c_str());
  gtk_widget_set_visible(quality_, !quality.empty());
  adw_navigation_page_set_title(page, session_->title().c_str());
  refreshKeys();
  gtk_widget_queue_draw(screen_);
}
}  // namespace

std::unique_ptr<Page> remotePage(Window &w, std::shared_ptr<core::Session> session) {
  return std::make_unique<RemotePage>(w, std::move(session));
}
}  // namespace gtk
