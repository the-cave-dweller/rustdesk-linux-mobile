#include <qrencode.h>

#include <map>

#include "Ui.h"

// A layout in lines, as the Wrap of Flutter.
struct RdWrap {
  GtkLayoutManager parent;
  int spacing;
};
struct RdWrapClass {
  GtkLayoutManagerClass parent;
};
G_DEFINE_TYPE(RdWrap, rd_wrap, GTK_TYPE_LAYOUT_MANAGER)

static int wrapLines(GtkWidget *w, int spacing, int width, bool place) {
  int x = 0, y = 0, tall = 0;
  for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
    if (!gtk_widget_should_layout(c)) continue;
    int cw, ch;
    gtk_widget_measure(c, GTK_ORIENTATION_HORIZONTAL, -1, nullptr, &cw, nullptr, nullptr);
    gtk_widget_measure(c, GTK_ORIENTATION_VERTICAL, cw, nullptr, &ch, nullptr, nullptr);
    // A widget without width is a new line.
    if (x > 0 && (x + cw > width || cw == 0)) x = 0, y += tall + spacing, tall = 0;
    if (place) {
      const GtkAllocation at{x, y, cw, ch};
      gtk_widget_size_allocate(c, &at, -1);
    }
    if (cw) x += cw + spacing;
    tall = std::max(tall, ch);
  }
  return y + tall;
}
static void rd_wrap_class_init(RdWrapClass *c) {
  auto *l = GTK_LAYOUT_MANAGER_CLASS(c);
  l->get_request_mode = [](GtkLayoutManager *, GtkWidget *) { return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH; };
  l->measure = [](GtkLayoutManager *m, GtkWidget *w, GtkOrientation o, int size, int *least, int *natural, int *, int *) {
    const int spacing = reinterpret_cast<RdWrap *>(m)->spacing;
    *least = *natural = 0;
    if (o == GTK_ORIENTATION_VERTICAL) {
      *least = *natural = wrapLines(w, spacing, size < 0 ? G_MAXINT : size, false);
      return;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
      int cw;
      if (!gtk_widget_should_layout(c)) continue;
      gtk_widget_measure(c, o, -1, nullptr, &cw, nullptr, nullptr);
      *least = std::max(*least, cw), *natural += cw + spacing;
    }
  };
  l->allocate = [](GtkLayoutManager *m, GtkWidget *w, int width, int, int) { wrapLines(w, reinterpret_cast<RdWrap *>(m)->spacing, width, true); };
}
static void rd_wrap_init(RdWrap *) {}

namespace gtk {
GtkWidget *wrapBox(int spacing) {
  GtkWidget *w = box(GTK_ORIENTATION_HORIZONTAL);
  auto *l = static_cast<RdWrap *>(g_object_new(rd_wrap_get_type(), nullptr));
  l->spacing = spacing;
  gtk_widget_set_layout_manager(w, GTK_LAYOUT_MANAGER(l));
  return w;
}

GtkWidget *keyButton(const std::string &text, const char *pic, std::function<void()> run) {
  GtkWidget *b = gtk_button_new();
  gtk_button_set_child(GTK_BUTTON(b), pic ? icon(pic, 18) : gtk_label_new(text.c_str()));
  css(b, "flat"), css(b, "rd-key");
  gtk_widget_set_focusable(b, FALSE);
  gtk_widget_set_focus_on_click(b, FALSE);
  if (!text.empty()) gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, text.c_str(), -1);
  on(b, "clicked", std::move(run));
  return b;
}

std::string iconName(const std::string &name) { return "rd-" + name + "-symbolic"; }

GtkWidget *icon(const std::string &name, int size) {
  GtkWidget *w = gtk_image_new_from_icon_name(iconName(name).c_str());
  gtk_image_set_pixel_size(GTK_IMAGE(w), size ? size : 24);
  return w;
}

GtkWidget *drawing(const std::string &name, int size) {
  if (name.find("<svg") == std::string::npos && name.rfind("auth-", 0) != 0) return icon(name, size);
  GtkWidget *w;
  if (name.rfind("auth-", 0) == 0) {
    w = gtk_image_new_from_icon_name(("rd-" + name).c_str());
  } else {
    GBytes *b = g_bytes_new(name.data(), name.size());
    GIcon *i = g_bytes_icon_new(b);
    w = gtk_image_new_from_gicon(i);
    g_object_unref(i), g_bytes_unref(b);
  }
  gtk_image_set_pixel_size(GTK_IMAGE(w), size);
  css(w, "rd-provider");  // they are drawn for a white background
  return w;
}

std::string colourClass(const std::string &colour) {
  static std::map<std::string, bool> made;
  const std::string name = "rd-c" + colour.substr(1);
  if (!made[name]) {
    made[name] = true;
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_string(p, ("." + name + " { background-color: " + colour + "; }").c_str());
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p);
  }
  return name;
}

GtkWidget *chip(const std::string &text, const std::string &colour, bool now, std::function<void(bool)> chosen, std::function<void(GtkWidget *)> menu) {
  GtkWidget *b = gtk_toggle_button_new(), *in = box(GTK_ORIENTATION_HORIZONTAL, 6);
  const std::string paint = colourClass(colour.empty() ? "#0071ff" : colour);
  GtkWidget *dot = nullptr;
  if (!colour.empty()) {
    dot = box(GTK_ORIENTATION_HORIZONTAL);
    css(dot, "rd-chip-dot"), css(dot, paint.c_str());
    gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
    add(in, dot);
  }
  GtkWidget *l = label(text);
  gtk_label_set_max_width_chars(GTK_LABEL(l), 24);
  add(in, l);
  gtk_button_set_child(GTK_BUTTON(b), in);
  css(b, "rd-chip");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), now);
  auto dress = [b, dot, paint] {
    const bool on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b));
    css(b, paint.c_str(), on);
    if (dot) css(dot, "on", on), css(dot, paint.c_str(), !on);
  };
  dress();
  on(b, "toggled", [b, dress, chosen = std::move(chosen)] { dress(), chosen(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))); });
  if (menu) {
    auto shared = std::make_shared<std::function<void(GtkWidget *)>>(std::move(menu));
    GtkGesture *hold = gtk_gesture_long_press_new(), *click = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(hold), GTK_PHASE_CAPTURE);
    on(hold, "pressed", [b, hold, shared] { gtk_gesture_set_state(hold, GTK_EVENT_SEQUENCE_CLAIMED), (*shared)(b); });
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_SECONDARY);
    on(click, "pressed", [b, shared] { (*shared)(b); });
    gtk_widget_add_controller(b, GTK_EVENT_CONTROLLER(hold)), gtk_widget_add_controller(b, GTK_EVENT_CONTROLLER(click));
  }
  return b;
}

GtkWidget *iconButton(const std::string &name, const std::string &label, std::function<void()> run) {
  GtkWidget *b = gtk_button_new();
  gtk_button_set_child(GTK_BUTTON(b), icon(name));
  css(b, "flat"), css(b, "rd-icon");
  gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
  if (!label.empty()) {
    gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, label.c_str(), -1);
    gtk_widget_set_tooltip_text(b, label.c_str());
  }
  if (run) on(b, "clicked", std::move(run));
  return b;
}

GtkWidget *label(const std::string &text, const char *name, bool wrap) {
  GtkWidget *l = gtk_label_new(text.c_str());
  gtk_label_set_xalign(GTK_LABEL(l), 0);
  if (wrap) {
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
  } else {
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
  }
  if (name) css(l, name);
  return l;
}

GtkWidget *box(GtkOrientation o, int spacing) { return gtk_box_new(o, spacing); }
void add(GtkWidget *b, GtkWidget *child) { gtk_box_append(GTK_BOX(b), child); }

void removeAll(GtkWidget *b) {
  while (GtkWidget *child = gtk_widget_get_first_child(b)) {
    if (GTK_IS_LIST_BOX(b)) {
      gtk_list_box_remove(GTK_LIST_BOX(b), child);
    } else {
      gtk_box_remove(GTK_BOX(b), child);
    }
  }
}

void css(GtkWidget *w, const char *name, bool on) {
  if (on) {
    gtk_widget_add_css_class(w, name);
  } else {
    gtk_widget_remove_css_class(w, name);
  }
}

void popMenu(GtkWidget *from, const core::Menu &menu, GtkPositionType side) {
  GtkWidget *popover = gtk_popover_new();
  css(popover, "menu"), css(popover, "rd-menu");
  gtk_popover_set_position(GTK_POPOVER(popover), side);
  gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
  GtkWidget *list = box(GTK_ORIENTATION_VERTICAL);
  const bool checks = std::any_of(menu.begin(), menu.end(), [](auto &i) { return i.checkable; });
  for (const core::MenuItem &i : menu) {
    if (i.separator) {
      add(list, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
      continue;
    }
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 14);
    if (!checks || !i.icon.empty()) {
      if (!i.icon.empty()) add(row, icon(i.icon, 20));
    }
    GtkWidget *text = label(i.label, nullptr, true);
    gtk_label_set_max_width_chars(GTK_LABEL(text), 27);
    gtk_label_set_natural_wrap_mode(GTK_LABEL(text), GTK_NATURAL_WRAP_NONE);
    gtk_widget_set_hexpand(text, TRUE);
    add(row, text);
    if (i.checkable) {
      GtkWidget *mark = icon("check", 20);
      gtk_widget_set_opacity(mark, i.checked ? 1 : 0);
      add(row, mark);
    }
    GtkWidget *b = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(b), row);
    css(b, "flat");
    if (i.destructive) css(b, "rd-destructive");
    gtk_widget_set_sensitive(b, i.enabled);
    on(b, "clicked", [popover, run = i.run] {
      gtk_popover_popdown(GTK_POPOVER(popover));
      // After the popover let the pointer go, as this may open another page.
      if (run) core::post(run);
    });
    add(list, b);
  }
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
  gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroll), TRUE);
  GtkWidget *root = GTK_WIDGET(gtk_widget_get_root(from));
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), std::max(200, gtk_widget_get_height(root) - 120));
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
  gtk_popover_set_child(GTK_POPOVER(popover), scroll);
  gtk_widget_set_parent(popover, from);
  // A popover has to be taken off its parent by hand; not while it closes.
  on(popover, "closed", [popover] { core::post([popover] { gtk_widget_unparent(popover); }); });
  gtk_popover_popup(GTK_POPOVER(popover));
}

GtkWidget *menuButton(const std::string &name, const std::string &text, std::function<core::Menu()> menu, GtkPositionType side) {
  GtkWidget *b = iconButton(name, text, {});
  on(b, "clicked", [b, menu = std::move(menu), side] { popMenu(b, menu(), side); });
  return b;
}

GdkTexture *qrCode(const std::string &text) {
  QRcode *q = QRcode_encodeString(text.c_str(), 0, QR_ECLEVEL_M, QR_MODE_8, 1);
  if (!q) return nullptr;
  constexpr int border = 3, dot = 6;
  const int size = (q->width + 2 * border) * dot;
  std::vector<uint8_t> grey(size_t(size) * size * 3, 255);
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x) {
      const int cx = x / dot - border, cy = y / dot - border;
      if (cx < 0 || cy < 0 || cx >= q->width || cy >= q->width || !(q->data[cy * q->width + cx] & 1)) continue;
      for (int c = 0; c < 3; ++c) grey[(size_t(y) * size + x) * 3 + c] = 0;
    }
  QRcode_free(q);
  GBytes *bytes = g_bytes_new(grey.data(), grey.size());
  GdkTexture *t = gdk_memory_texture_new(size, size, GDK_MEMORY_R8G8B8, bytes, size_t(size) * 3);
  g_bytes_unref(bytes);
  return t;
}
}  // namespace gtk
