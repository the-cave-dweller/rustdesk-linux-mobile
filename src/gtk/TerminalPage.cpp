// Terminals of the other side, drawn by cells, with the keys a phone lacks.
#include <cmath>

#include "Keyboard.h"
#include "Keys.h"
#include "Terminal.h"

struct RdCells {
  GtkWidget parent;
  core::Terminal *terminal;
  PangoLayout *layout;
  double cell_w, cell_h;
  int size;       // of the letters
  double scroll;  // lines above the last screen
};
struct RdCellsClass {
  GtkWidgetClass parent;
};
G_DEFINE_TYPE(RdCells, rd_cells, GTK_TYPE_WIDGET)

static void rd_cells_font(RdCells *me) {
  g_clear_object(&me->layout);
  me->layout = gtk_widget_create_pango_layout(GTK_WIDGET(me), "MMMMMMMMMM");
  PangoFontDescription *f = pango_font_description_from_string("monospace");
  pango_font_description_set_absolute_size(f, me->size * PANGO_SCALE);
  pango_layout_set_font_description(me->layout, f);
  pango_font_description_free(f);
  int w, h;
  pango_layout_get_size(me->layout, &w, &h);
  me->cell_w = double(w) / PANGO_SCALE / 10, me->cell_h = std::ceil(double(h) / PANGO_SCALE);
}

static GdkRGBA rgb(uint32_t c) { return {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, 1}; }

static void rd_cells_snapshot(GtkWidget *w, GtkSnapshot *s) {
  auto *me = reinterpret_cast<RdCells *>(w);
  const float width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
  const graphene_rect_t all = GRAPHENE_RECT_INIT(0, 0, width, height);
  const GdkRGBA paper = rgb(0x1e1e1e), ink = rgb(0xdadada);
  gtk_snapshot_append_color(s, &paper, &all);
  core::Terminal::Screen *t = me->terminal ? me->terminal->screen() : nullptr;
  if (!t || !me->layout) return;
  const int above = int(me->scroll);
  gtk_snapshot_push_clip(s, &all);
  for (int row = 0; row < t->rows; ++row) {
    const core::Terminal::Line line = t->line(row - above);
    const float y = float(row * me->cell_h);
    for (size_t c = 0; c < line.size(); ++c)
      if (!line[c].default_bg) {
        const GdkRGBA b = rgb(line[c].bg);
        const graphene_rect_t r = GRAPHENE_RECT_INIT(float(c * me->cell_w), y, float(std::max(1, line[c].width) * me->cell_w + 0.5), float(me->cell_h));
        gtk_snapshot_append_color(s, &b, &r);
      }
    // Letters of the same look together; anything that is not plain ASCII by
    // itself, as its width may not be the one of a cell.
    for (size_t c = 0; c < line.size();) {
      const auto &first = line[c];
      if (first.text.empty() || first.text == " ") {
        ++c;
        continue;
      }
      auto plain = [](const core::Terminal::Cell &x) { return x.text.size() == 1 && x.width == 1; };
      std::string text = first.text;
      size_t end = c + 1;
      if (plain(first))
        while (end < line.size() && (plain(line[end]) || line[end].text.empty()) && line[end].fg == first.fg && line[end].default_fg == first.default_fg &&
               line[end].bold == first.bold && line[end].italic == first.italic && line[end].underline == first.underline && line[end].strike == first.strike)
          text += line[end].text.empty() ? " " : line[end].text, ++end;
      pango_layout_set_text(me->layout, text.c_str(), int(text.size()));
      PangoAttrList *a = pango_attr_list_new();
      if (first.bold) pango_attr_list_insert(a, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
      if (first.italic) pango_attr_list_insert(a, pango_attr_style_new(PANGO_STYLE_ITALIC));
      if (first.underline) pango_attr_list_insert(a, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
      if (first.strike) pango_attr_list_insert(a, pango_attr_strikethrough_new(TRUE));
      pango_layout_set_attributes(me->layout, a);
      pango_attr_list_unref(a);
      const graphene_point_t at = GRAPHENE_POINT_INIT(float(c * me->cell_w), y);
      const GdkRGBA colour = first.default_fg ? ink : rgb(first.fg);
      gtk_snapshot_save(s);
      gtk_snapshot_translate(s, &at);
      gtk_snapshot_append_layout(s, me->layout, &colour);
      gtk_snapshot_restore(s);
      c = end;
    }
  }
  if (t->cursor_visible && !t->over && t->cursor_row + above < t->rows) {
    const GdkRGBA cursor{0.4f, 0.7f, 1, 0.65f};
    const graphene_rect_t r = GRAPHENE_RECT_INIT(float(t->cursor_column * me->cell_w), float((t->cursor_row + above) * me->cell_h), float(me->cell_w), float(me->cell_h));
    gtk_snapshot_append_color(s, &cursor, &r);
  }
  gtk_snapshot_pop(s);
}

static void rd_cells_size_allocate(GtkWidget *w, int width, int height, int) {
  auto *me = reinterpret_cast<RdCells *>(w);
  if (!me->layout) rd_cells_font(me);
  if (!me->terminal || width < 10 || height < 10) return;
  const int rows = int(height / me->cell_h), columns = int(width / me->cell_w);
  // It tells others, who change widgets: not inside a layout.
  core::post([me = static_cast<RdCells *>(g_object_ref(me)), rows, columns] {
    if (me->terminal) me->terminal->resize(rows, columns);
    g_object_unref(me);
  });
}
static void rd_cells_dispose(GObject *o) {
  g_clear_object(&reinterpret_cast<RdCells *>(o)->layout);
  reinterpret_cast<RdCells *>(o)->terminal = nullptr;
  G_OBJECT_CLASS(rd_cells_parent_class)->dispose(o);
}
static void rd_cells_class_init(RdCellsClass *c) {
  G_OBJECT_CLASS(c)->dispose = rd_cells_dispose;
  GTK_WIDGET_CLASS(c)->snapshot = rd_cells_snapshot;
  GTK_WIDGET_CLASS(c)->size_allocate = rd_cells_size_allocate;
  gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(c), GTK_ACCESSIBLE_ROLE_TERMINAL);
}
static void rd_cells_init(RdCells *c) { c->size = 13; }

namespace gtk {
namespace {
class TerminalPage : public Page, public core::SessionView {
 public:
  TerminalPage(Window &w, std::shared_ptr<core::Session> session);
  ~TerminalPage() override;
  void frame(const uint8_t *, int, int) override {}
  void canvasChanged() override {}
  void pointerChanged() override {}
  void changed() override { refresh(); }
  void closed() override;

 private:
  RdCells *cells() { return reinterpret_cast<RdCells *>(cells_); }
  void refresh();
  void scrollBy(double lines);
  void copyScreen();

  Window &window_;
  std::shared_ptr<core::Session> session_;
  std::shared_ptr<core::Terminal> terminal_;
  GtkWidget *cells_, *tabs_, *title_, *ctrl_, *alt_;
  std::unique_ptr<Keyboard> keyboard_;
  std::string tabs_shown_;
  int listener_ = 0;
  double scroll_ = 0, size_before_ = 0, dragged_ = 0;
  bool over_done_ = false, started_ = false;
};

TerminalPage::TerminalPage(Window &w, std::shared_ptr<core::Session> session) : window_(w), session_(std::move(session)) {
  session_->setView(this);
  session_->start();
  terminal_ = session_->terminal;

  GtkWidget *bars = adw_toolbar_view_new(), *header = adw_header_bar_new();
  adw_header_bar_set_show_back_button(ADW_HEADER_BAR(header), FALSE);
  // The cross of the page is enough, and there is no room for two.
  adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(header), FALSE);
  adw_header_bar_pack_start(ADW_HEADER_BAR(header), iconButton("close", tr("Disconnect"), [this] { session_->askClose(); }));
  title_ = adw_window_title_new(tr("Terminal").c_str(), session_->title().c_str());
  adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), title_);
  adw_header_bar_pack_end(ADW_HEADER_BAR(header), menuButton("more", tr("More"), [this] {
    core::Menu m{{tr("New tab"), "add", [t = terminal_] { t->open(); }},
                 {tr("Paste"), "paste", [this, t = terminal_] { window_.paste([t, keep = session_](const std::string &s) { t->paste(s); }); }},
                 {tr("Copy"), "copy", [this] { copyScreen(); }},
                 {tr("Close"), "close", [t = terminal_] { t->closeCurrent(); }}};
    return m;
  }));
  adw_header_bar_pack_end(ADW_HEADER_BAR(header), iconButton("keyboard", tr("Keyboard"), [this] { keyboard_->show(!keyboard_->shown()); }));
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), header);
  tabs_ = box(GTK_ORIENTATION_HORIZONTAL, 2);
  css(tabs_, "rd-shells");
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(bars), tabs_);

  cells_ = GTK_WIDGET(g_object_new(rd_cells_get_type(), nullptr));
  cells()->terminal = terminal_.get();
  gtk_widget_set_focusable(cells_, TRUE);
  gtk_widget_set_vexpand(cells_, TRUE), gtk_widget_set_hexpand(cells_, TRUE);
  gtk_widget_set_overflow(cells_, GTK_OVERFLOW_HIDDEN);
  GtkWidget *body = box(GTK_ORIENTATION_VERTICAL);
  add(body, cells_);
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(bars), body);

  GtkWidget *keys = wrapBox(2);
  css(keys, "rd-keys"), css(keys, "solid");
  for (const core::KeyCap &k : core::terminalKeys()) {
    GtkWidget *b = keyButton(k.text, k.icon.empty() ? nullptr : k.icon.c_str(), [this, k] {
      if (k.key == "Ctrl") {
        terminal_->ctrl = !terminal_->ctrl, refresh();
      } else if (k.key == "Alt") {
        terminal_->alt = !terminal_->alt, refresh();
      } else {
        scroll_ = 0;
        k.writes ? terminal_->type(k.key) : terminal_->key(k.key);
      }
    });
    if (k.key == "Ctrl") ctrl_ = b;
    if (k.key == "Alt") alt_ = b;
    add(keys, b);
  }
  add(body, keys);

  auto press = [this](const std::string &name) {
    const std::string key = core::terminalKey(name);
    if (key.empty()) return false;
    scroll_ = 0;
    terminal_->key(key);
    return true;
  };
  keyboard_ = std::make_unique<Keyboard>(cells_, GTK_INPUT_PURPOSE_TERMINAL, Keyboard::Actions{
      [this](const std::string &t) { scroll_ = 0, terminal_->type(t); },
      [press](const std::string &name) { press(name); },
      [this, press](guint keyval, guint, GdkModifierType state, bool down) {
        if (!down) return false;
        const bool c = state & GDK_CONTROL_MASK, a = state & GDK_ALT_MASK, s = state & GDK_SHIFT_MASK;
        if (c && s && (keyval == GDK_KEY_V || keyval == GDK_KEY_v)) {
          window_.paste([t = terminal_](const std::string &text) { t->paste(text); });
          return true;
        }
        const char *name = gdk_keyval_name(keyval);
        if (c) terminal_->ctrl = true;
        if (a) terminal_->alt = true;
        if (name && press(name)) return true;
        const gunichar u = gdk_keyval_to_unicode(keyval);
        if (!u) {
          if (c || a) terminal_->ctrl = terminal_->alt = false;
          return false;
        }
        char b[7] = "";
        g_unichar_to_utf8(u, b);
        scroll_ = 0;
        terminal_->type(b);
        return true;
      }});

  // One finger looks back, two change the size of the letters.
  GtkGesture *drag = gtk_gesture_drag_new();
  on(drag, "drag-begin", [this] { dragged_ = 0; });
  g_signal_connect(drag, "drag-update", G_CALLBACK(+[](GtkGestureDrag *, double, double y, TerminalPage *p) {
    const double lines = std::trunc((y - p->dragged_) / p->cells()->cell_h);
    if (lines == 0) return;
    p->dragged_ += lines * p->cells()->cell_h;
    p->scrollBy(lines);
  }), this);
  g_signal_connect(drag, "drag-end", G_CALLBACK(+[](GtkGestureDrag *, double x, double y, TerminalPage *p) {
    if (std::hypot(x, y) < 8) p->keyboard_->show(true);
  }), this);
  gtk_widget_add_controller(cells_, GTK_EVENT_CONTROLLER(drag));
  GtkGesture *pinch = gtk_gesture_zoom_new();
  on(pinch, "begin", [this] { size_before_ = cells()->size; });
  g_signal_connect(pinch, "scale-changed", G_CALLBACK(+[](GtkGestureZoom *, double by, TerminalPage *p) {
    const int size = int(std::clamp(p->size_before_ * by, 7.0, 32.0));
    if (size == p->cells()->size) return;
    p->cells()->size = size;
    rd_cells_font(p->cells());
    gtk_widget_queue_resize(p->cells_);
  }), this);
  gtk_widget_add_controller(cells_, GTK_EVENT_CONTROLLER(pinch));
  GtkEventController *wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  g_signal_connect(wheel, "scroll", G_CALLBACK(+[](GtkEventControllerScroll *, double, double dy, TerminalPage *p) -> gboolean {
    p->scrollBy(-dy * 3);
    return TRUE;
  }), this);
  gtk_widget_add_controller(cells_, wheel);

  page = adw_navigation_page_new(bars, tr("Terminal").c_str());
  adw_navigation_page_set_can_pop(page, FALSE);
  on(page, "shown", [this] { gtk_widget_grab_focus(cells_); });
  listener_ = terminal_->changed.connect([this] { refresh(); });
  refresh();
}

TerminalPage::~TerminalPage() {
  session_->setView(nullptr);
  terminal_->changed.disconnect(listener_);
  if (GTK_IS_WIDGET(cells_)) cells()->terminal = nullptr;
}

void TerminalPage::closed() {
  if (over_done_) return;
  over_done_ = true;
  cells()->terminal = nullptr;
  keyboard_->show(false);
  window_.pop();
}

void TerminalPage::scrollBy(double lines) {
  auto *s = terminal_->screen();
  scroll_ = std::clamp(scroll_ + lines, 0.0, s ? double(s->history.size()) : 0.0);
  refresh();
}

void TerminalPage::copyScreen() {
  auto *s = terminal_->screen();
  if (!s) return;
  window_.copy(s->allText()), window_.toast(tr("Copied"));
}

void TerminalPage::refresh() {
  if (over_done_) return;
  cells()->scroll = scroll_;
  css(ctrl_, "on", terminal_->ctrl), css(alt_, "on", terminal_->alt);
  auto *s = terminal_->screen();
  if (s && s->opened && !started_) {
    started_ = true;
    keyboard_->show(true);
  }
  adw_window_title_set_title(ADW_WINDOW_TITLE(title_), s && !s->title.empty() ? s->title.c_str() : tr("Terminal").c_str());
  adw_window_title_set_subtitle(ADW_WINDOW_TITLE(title_), session_->title().c_str());
  std::string key;
  for (auto &o : terminal_->screens) key += std::to_string(o->id) + (o->over ? "x" : "") + ",";
  key += std::to_string(terminal_->current);
  if (key != tabs_shown_) {
    tabs_shown_ = key;
    removeAll(tabs_);
    gtk_widget_set_visible(tabs_, terminal_->screens.size() > 1);
    for (size_t i = 0; i < terminal_->screens.size(); ++i) {
      GtkWidget *b = gtk_button_new_with_label((tr("Terminal") + " " + std::to_string(terminal_->screens[i]->id)).c_str());
      css(b, "flat"), css(b, "rd-shell"), css(b, "on", int(i) == terminal_->current);
      gtk_widget_set_focus_on_click(b, FALSE);
      on(b, "clicked", [this, i] { core::post([this, t = terminal_, i] { scroll_ = 0, t->select(int(i)); }); });
      add(tabs_, b);
    }
  }
  gtk_widget_queue_draw(cells_);
}
}  // namespace

std::unique_ptr<Page> terminalPage(Window &w, std::shared_ptr<core::Session> session) {
  return std::make_unique<TerminalPage>(w, std::move(session));
}
}  // namespace gtk
