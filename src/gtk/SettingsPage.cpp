// Draws the rows of core::Settings.
#include "Ui.h"

namespace gtk {
namespace {
struct Shown {
  std::vector<core::Section> sections;
  struct Line {
    GtkWidget *row, *control = nullptr, *value = nullptr, *warning = nullptr, *edit = nullptr;
    gulong handler = 0;
  };
  std::vector<std::vector<Line>> lines;
};

// Whether the same widgets can show the new rows.
bool alike(const std::vector<core::Section> &a, const std::vector<core::Section> &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].title != b[i].title || a[i].rows.size() != b[i].rows.size()) return false;
    for (size_t j = 0; j < a[i].rows.size(); ++j) {
      const core::Row &x = a[i].rows[j], &y = b[i].rows[j];
      if (x.kind != y.kind || x.title != y.title || x.icon != y.icon || !x.edit != !y.edit) return false;
    }
  }
  return true;
}
}  // namespace

GtkWidget *settingsPage(Window &w, const std::string &name) {
  auto &settings = w.app().settings;
  auto &account = w.app().account;
  GtkWidget *page = box(GTK_ORIENTATION_VERTICAL, 18);
  css(page, "rd-page");
  GtkWidget *scroll = gtk_scrolled_window_new(), *clamp = adw_clamp_new();
  adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 640);
  adw_clamp_set_child(ADW_CLAMP(clamp), page);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), clamp);

  auto shown = std::make_shared<Shown>();
  auto dress = [shown](size_t i, size_t j) {
    const core::Row &r = shown->sections[i].rows[j];
    Shown::Line &l = shown->lines[i][j];
    adw_action_row_set_subtitle(ADW_ACTION_ROW(l.row), r.subtitle.c_str());
    gtk_widget_set_sensitive(l.row, r.enabled);
    if (l.control) {
      g_signal_handler_block(l.control, l.handler);
      gtk_switch_set_active(GTK_SWITCH(l.control), r.on);
      g_signal_handler_unblock(l.control, l.handler);
    }
    if (l.value) gtk_label_set_text(GTK_LABEL(l.value), r.value.c_str());
    if (l.warning) gtk_widget_set_visible(l.warning, r.warning);
  };
  auto fill = [&settings, name, page, shown, dress] {
    auto now = settings.page(name);
    const bool same = alike(shown->sections, now);
    shown->sections = std::move(now);
    if (!same) {
      removeAll(page);
      shown->lines.clear();
    }
    for (size_t i = 0; i < shown->sections.size(); ++i) {
      if (!same) {
        shown->lines.emplace_back();
        GtkWidget *group = adw_preferences_group_new();
        char *title = g_markup_escape_text(shown->sections[i].title.c_str(), -1);
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(group), title);
        g_free(title);
        add(page, group);
        for (size_t j = 0; j < shown->sections[i].rows.size(); ++j) {
          const core::Row &r = shown->sections[i].rows[j];
          Shown::Line l;
          l.row = adw_action_row_new();
          adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(l.row), FALSE);
          adw_preferences_row_set_title(ADW_PREFERENCES_ROW(l.row), r.title.c_str());
          if (!r.icon.empty()) adw_action_row_add_prefix(ADW_ACTION_ROW(l.row), icon(r.icon, 22));
          l.warning = icon("warning", 20);
          css(l.warning, "warning");
          adw_action_row_add_suffix(ADW_ACTION_ROW(l.row), l.warning);
          if (r.edit)
            adw_action_row_add_suffix(ADW_ACTION_ROW(l.row), iconButton("edit", tr("Edit"), [shown, i, j] {
              if (shown->sections[i].rows[j].edit) shown->sections[i].rows[j].edit();
            }));
          if (r.kind == core::Row::Switch) {
            l.control = gtk_switch_new();
            gtk_widget_set_valign(l.control, GTK_ALIGN_CENTER);
            l.handler = on(l.control, "notify::active", [shown, i, j, s = l.control] {
              // Later: what it does may fill the page again.
              core::post([f = shown->sections[i].rows[j].toggled, now = bool(gtk_switch_get_active(GTK_SWITCH(s)))] {
                if (f) f(now);
              });
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(l.row), l.control);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(l.row), l.control);
          } else {
            l.value = label("", "dim-label");
            gtk_label_set_ellipsize(GTK_LABEL(l.value), PANGO_ELLIPSIZE_MIDDLE);
            gtk_label_set_max_width_chars(GTK_LABEL(l.value), 20);
            adw_action_row_add_suffix(ADW_ACTION_ROW(l.row), l.value);
            if (r.arrow) adw_action_row_add_suffix(ADW_ACTION_ROW(l.row), icon("arrow", 20));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(l.row), bool(r.run));
            on(l.row, "activated", [shown, i, j] {
              if (auto f = shown->sections[i].rows[j].run) core::post(f);
            });
          }
          adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), l.row);
          shown->lines[i].push_back(l);
        }
      }
      for (size_t j = 0; j < shown->sections[i].rows.size(); ++j) dress(i, j);
    }
  };
  fill();
  const int a = settings.changed.connect(fill), b = account.changed.connect(fill);
  // The core learns about its server and its key a moment after the start.
  on(page, "map", fill);
  atEnd(page, [&settings, &account, a, b] { settings.changed.disconnect(a), account.changed.disconnect(b); });
  return scroll;
}
}  // namespace gtk
