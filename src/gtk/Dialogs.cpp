#include "Dialogs.h"

#include <algorithm>

namespace gtk {
using core::Button;
using core::Dialog;
using core::Item;

Window::OpenDialog::OpenDialog(Window &w, const Dialog &d) : window(w) {
  dialog = adw_dialog_new();
  g_object_ref_sink(dialog);
  adw_dialog_set_content_width(dialog, 400);
  adw_dialog_set_follows_content_size(dialog, FALSE);
  g_signal_connect(dialog, "close-attempt", G_CALLBACK(+[](AdwDialog *, OpenDialog *o) {
    if (!o->what.cancel.empty()) o->press(o->what.cancel);
  }), this);
  g_signal_connect(dialog, "closed", G_CALLBACK(+[](AdwDialog *, OpenDialog *o) {
    // Closed by the person. Not now, as the widget is still in its signal.
    core::post([w = &o->window, tag = o->what.tag, serial = o->serial] {
      auto found = w->dialogs_.find(tag);
      if (found == w->dialogs_.end() || found->second->serial != serial) return;
      auto gone = std::move(found->second);
      w->dialogs_.erase(found);
      if (!gone->what.cancel.empty() && gone->what.answer) gone->what.answer(gone->what.cancel, gone->values_);
    });
  }), this);
  show(d);
}

Window::OpenDialog::~OpenDialog() {
  g_signal_handlers_disconnect_by_data(dialog, this);
  // Nothing on it can be used any more while it leaves.
  if (GtkWidget *all = adw_dialog_get_child(dialog)) gtk_widget_set_sensitive(all, FALSE);
  g_object_unref(dialog);
}

void Window::OpenDialog::show(const Dialog &d) {
  static int last = 0;
  serial = ++last;
  what = d;
  values_ = core::json::object();
  items_.clear(), buttons_.clear(), later_.clear();
  timer_.stop();
  first_ = nullptr, listens_ = nullptr;
  adw_dialog_set_can_close(dialog, !d.locked);
  build();
}

void Window::OpenDialog::build() {
  GtkWidget *all = box(GTK_ORIENTATION_VERTICAL, 12);
  css(all, "rd-dialog");

  GtkWidget *head = box(GTK_ORIENTATION_HORIZONTAL, 12);
  if (what.icon == "wait") {
    GtkWidget *s = gtk_spinner_new();
    gtk_spinner_start(GTK_SPINNER(s));
    gtk_widget_set_size_request(s, 26, 26);
    add(head, s);
  } else if (!what.icon.empty()) {
    GtkWidget *i = icon(what.icon, 26);
    css(i, what.icon == "error" ? "error" : what.icon == "warning" ? "warning" : "accent");
    gtk_widget_set_valign(i, GTK_ALIGN_START);
    add(head, i);
  }
  if (!what.title.empty()) {
    GtkWidget *t = label(what.title, "title-3", true);
    gtk_widget_set_hexpand(t, TRUE);
    add(head, t);
    adw_dialog_set_title(dialog, what.title.c_str());
  }
  if (gtk_widget_get_first_child(head)) {
    add(all, head);
  } else {
    g_object_ref_sink(head), g_object_unref(head);
  }

  GtkWidget *content = content_ = box(GTK_ORIENTATION_VERTICAL, 10);
  if (!what.text.empty()) {
    GtkWidget *t = label(what.text, nullptr, true);
    gtk_label_set_selectable(GTK_LABEL(t), TRUE);
    gtk_widget_set_can_focus(t, FALSE);
    add(content, t);
  }
  list_ = nullptr;  // rows in a line share a list
  for (const Item &i : what.items) addItem(content, list_, i);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
  gtk_widget_set_vexpand(scroll, TRUE);
  add(all, scroll);
  gtk_widget_set_visible(scroll, gtk_widget_get_first_child(content) != nullptr);

  error_ = label("", "error", true);
  gtk_widget_set_visible(error_, FALSE);
  add(all, error_);

  buttons_box_ = box(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_halign(buttons_box_, GTK_ALIGN_FILL);
  spinner_ = gtk_spinner_new();
  gtk_widget_set_visible(spinner_, FALSE);
  size_t letters = 0;
  for (const Button &b : what.buttons) letters += g_utf8_strlen(b.label.c_str(), -1) + 4;
  if (letters > 40) gtk_orientable_set_orientation(GTK_ORIENTABLE(buttons_box_), GTK_ORIENTATION_VERTICAL);
  add(buttons_box_, spinner_);
  for (const Button &b : what.buttons) {
    GtkWidget *w = gtk_button_new_with_label(b.label.c_str());
    css(w, "rd-dialog-button");
    if (b.style == Button::Suggested) css(w, "suggested-action");
    if (b.style == Button::Destructive) css(w, "destructive-action");
    gtk_widget_set_hexpand(w, TRUE);
    follow(w, "clicked", [this, id = b.id] { press(id); });
    add(buttons_box_, w);
    buttons_[b.id] = w;
  }
  add(all, buttons_box_);
  if (listens_) gtk_widget_add_controller(all, listens_);
  adw_dialog_set_child(dialog, all);
  // Ready to be written in, which brings the keyboard of the phone.
  auto button = [this](const std::string &id) {
    auto found = buttons_.find(id);
    return found == buttons_.end() ? nullptr : found->second;
  };
  if (GtkWidget *w = first_ ? first_ : button(what.submit) ? button(what.submit) : button(what.cancel)) adw_dialog_set_focus(dialog, w);
  if (auto s = buttons_.find(what.submit); s != buttons_.end()) adw_dialog_set_default_widget(dialog, s->second);

  if (!what.counting.empty()) {
    left_ = what.seconds;
    count();
    timer_.every(1000, [this] { --left_, count(); });
  }
  refresh();
}

void Window::OpenDialog::more(const std::vector<Item> &items) {
  list_ = nullptr;
  for (const Item &i : items) addItem(content_, list_, i);
  gtk_widget_set_visible(gtk_widget_get_ancestor(content_, GTK_TYPE_SCROLLED_WINDOW), TRUE);
  refresh();
}

void Window::OpenDialog::count() {
  GtkWidget *b = buttons_[what.counting];
  std::string text;
  for (const Button &x : what.buttons)
    if (x.id == what.counting) text = x.label;
  if (left_ > 0) {
    gtk_button_set_label(GTK_BUTTON(b), (text + " (" + std::to_string(left_) + "s)").c_str());
    if (what.wait_buttons) gtk_widget_set_sensitive(b, FALSE);
    return;
  }
  timer_.stop();
  gtk_button_set_label(GTK_BUTTON(b), text.c_str());
  gtk_widget_set_sensitive(b, TRUE);
  if (!what.wait_buttons) press(what.counting);
}

void Window::OpenDialog::set(const std::string &key, const std::string &value, bool tell) {
  if (key.empty() || values_.value(key, std::string("\x01")) == value) return;
  values_[key] = value;
  if (!tell) return;
  gtk_widget_set_visible(error_, FALSE);
  refresh();
  if (what.changed) {
    auto f = what.changed;
    f(key, value);
  }
}

// Shows and hides what depends on another item.
void Window::OpenDialog::refresh() {
  for (const Shown &s : items_) {
    const size_t at = s.item.only_when.find('=');
    if (at == std::string::npos) continue;
    gtk_widget_set_visible(s.whole, core::text(values_, s.item.only_when.substr(0, at).c_str()) == s.item.only_when.substr(at + 1));
  }
  fit();
}

// As tall as its contents: a list of rows says it needs less than it does.
void Window::OpenDialog::fit() {
  GtkWidget *all = adw_dialog_get_child(dialog);
  if (!all) return;
  const int room = gtk_widget_get_width(window.window());
  int least, natural;
  gtk_widget_measure(all, GTK_ORIENTATION_VERTICAL, room > 0 ? std::min(400, room - 70) : 290, &least, &natural, nullptr, nullptr);
  natural = std::max(least, natural);
  adw_dialog_set_content_height(dialog, natural);
  // A sheet from below is never smaller than half a screen: what asks for less
  // is a card in the middle, as on Android.
  adw_dialog_set_presentation_mode(dialog, natural < 350 ? ADW_DIALOG_FLOATING : ADW_DIALOG_AUTO);
}

void Window::OpenDialog::addItem(GtkWidget *content, GtkWidget *&list, const Item &i) {
  auto row = [&](GtkWidget *w) {
    if (!list) {
      list = gtk_list_box_new();
      gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
      css(list, "boxed-list");
      add(content, list);
    }
    gtk_list_box_append(GTK_LIST_BOX(list), w);
    items_.push_back({i, w});
  };
  auto apart = [&](GtkWidget *w) {
    list = nullptr;
    add(content, w);
    items_.push_back({i, w});
  };
  switch (i.kind) {
    case Item::Text:
      apart(label(i.label, i.quiet ? "dim-label" : nullptr, true));
      if (i.quiet) css(items_.back().whole, "caption"), gtk_label_set_selectable(GTK_LABEL(items_.back().whole), TRUE), gtk_widget_set_can_focus(items_.back().whole, FALSE);
      break;
    case Item::Entry: {
      set(i.key, i.value, false);
      if (i.multiline) {
        GtkWidget *view = gtk_text_view_new();
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
        gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 12), gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 12);
        gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 10), gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(view), 10);
        if (!first_) first_ = view;
        GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
        gtk_text_buffer_set_text(buffer, i.value.c_str(), -1);
        gtk_widget_set_size_request(view, -1, 110);
        css(view, "rd-text"), css(view, "card");
        follow(buffer, "changed", [this, buffer, key = i.key] {
          GtkTextIter a, b;
          gtk_text_buffer_get_bounds(buffer, &a, &b);
          char *t = gtk_text_buffer_get_text(buffer, &a, &b, FALSE);
          set(key, t);
          g_free(t);
        });
        apart(view);
        break;
      }
      GtkWidget *w = i.secret ? adw_password_entry_row_new() : adw_entry_row_new();
      const std::string title = i.label.empty() ? i.hint : i.hint.empty() ? i.label : i.label + " · " + i.hint;
      adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(w), FALSE);
      adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w), title.c_str());
      gtk_editable_set_text(GTK_EDITABLE(w), i.value.c_str());
      adw_entry_row_set_input_hints(ADW_ENTRY_ROW(w), GtkInputHints(GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_LOWERCASE | GTK_INPUT_HINT_NO_EMOJI));
      if (i.digits) adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(w), GTK_INPUT_PURPOSE_DIGITS);
      if (!first_) first_ = w;
      follow(w, "changed", [this, w, key = i.key] { set(key, gtk_editable_get_text(GTK_EDITABLE(w))); });
      follow(w, "entry-activated", [this] {
        if (!what.submit.empty()) core::post([this, now = serial, w = &window, tag = what.tag] {
          auto found = w->dialogs_.find(tag);
          if (found != w->dialogs_.end() && found->second.get() == this && serial == now) press(what.submit);
        });
      });
      row(w);
      break;
    }
    case Item::Check: {
      set(i.key, i.value, false);
      GtkWidget *w = adw_action_row_new();
      adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(w), FALSE);
      adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w), i.label.c_str());
      GtkWidget *c = gtk_check_button_new();
      css(c, "selection-mode");
      gtk_widget_set_valign(c, GTK_ALIGN_CENTER);
      gtk_check_button_set_active(GTK_CHECK_BUTTON(c), i.value == "Y");
      adw_action_row_add_prefix(ADW_ACTION_ROW(w), c);
      adw_action_row_set_activatable_widget(ADW_ACTION_ROW(w), c);
      gtk_widget_set_sensitive(w, i.enabled);
      follow(c, "toggled", [this, c, key = i.key] { set(key, gtk_check_button_get_active(GTK_CHECK_BUTTON(c)) ? "Y" : ""); });
      row(w);
      break;
    }
    case Item::Radio: {
      set(i.key, i.value, false);
      list = nullptr;
      GtkWidget *group = nullptr;
      for (const core::Choice &o : i.choices) {
        GtkWidget *w = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(w), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w), o.label.c_str());
        GtkWidget *c = gtk_check_button_new();
        gtk_widget_set_valign(c, GTK_ALIGN_CENTER);
        if (group) {
          gtk_check_button_set_group(GTK_CHECK_BUTTON(c), GTK_CHECK_BUTTON(group));
        } else {
          group = c;
        }
        gtk_check_button_set_active(GTK_CHECK_BUTTON(c), o.value == i.value);
        adw_action_row_add_prefix(ADW_ACTION_ROW(w), c);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(w), c);
        gtk_widget_set_sensitive(w, o.enabled && i.enabled);
        follow(c, "toggled", [this, c, key = i.key, value = o.value] {
          if (gtk_check_button_get_active(GTK_CHECK_BUTTON(c))) set(key, value);
        });
        row(w);
      }
      list = nullptr;
      break;
    }
    case Item::Slider: {
      const double value = g_ascii_strtod(i.value.c_str(), nullptr);
      set(i.key, i.value, false);
      GtkWidget *whole = box(GTK_ORIENTATION_VERTICAL);
      GtkWidget *top = box(GTK_ORIENTATION_HORIZONTAL);
      GtkWidget *name = label(i.label), *number = label("", "numeric");
      gtk_widget_set_hexpand(name, TRUE);
      add(top, name), add(top, number), add(whole, top);
      GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, i.from, i.to, i.step);
      auto show = [number, unit = i.unit, scale] {
        gtk_label_set_text(GTK_LABEL(number), (std::to_string(int(std::lround(gtk_range_get_value(GTK_RANGE(scale))))) + unit).c_str());
      };
      gtk_range_set_value(GTK_RANGE(scale), value);
      show();
      later_[i.key] = std::make_unique<core::Timer>();
      follow(scale, "value-changed", [this, scale, show, key = i.key] {
        show();
        // The other side is told when the finger rests, not at each step.
        later_[key]->once(120, [this, scale, key] { set(key, std::to_string(int(std::lround(gtk_range_get_value(GTK_RANGE(scale)))))); });
      });
      add(whole, scale);
      apart(whole);
      break;
    }
    case Item::Separator:
      list = nullptr;
      break;
    case Item::Code: {
      GdkTexture *t = qrCode(i.value);
      GtkWidget *p = gtk_picture_new_for_paintable(GDK_PAINTABLE(t));
      if (t) g_object_unref(t);
      gtk_picture_set_can_shrink(GTK_PICTURE(p), TRUE);
      gtk_widget_set_size_request(p, 180, 180);
      gtk_widget_set_halign(p, GTK_ALIGN_CENTER);
      apart(p);
      break;
    }
    case Item::Link: {
      GtkWidget *w = adw_action_row_new();
      adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(w), FALSE);
      adw_preferences_row_set_title(ADW_PREFERENCES_ROW(w), i.label.c_str());
      if (!i.icon.empty()) adw_action_row_add_prefix(ADW_ACTION_ROW(w), drawing(i.icon, 22));
      if (i.short_) adw_action_row_set_title_lines(ADW_ACTION_ROW(w), 1);
      gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(w), TRUE);
      adw_action_row_add_suffix(ADW_ACTION_ROW(w), icon("arrow", 20));
      on(w, "activated", [run = i.run] { core::post(run); });
      row(w);
      break;
    }
    case Item::Tiles: {
      set(i.key, i.value, false);
      GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 8);
      gtk_widget_set_halign(line, GTK_ALIGN_CENTER);
      GtkWidget *group = nullptr;
      for (const core::Choice &o : i.choices) {
        GtkWidget *b = gtk_toggle_button_new_with_label(o.label.c_str());
        css(b, "rd-tile");
        if (group) {
          gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(group));
        } else {
          group = b;
        }
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), o.value == i.value);
        follow(b, "toggled", [this, b, key = i.key, value = o.value] {
          if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))) set(key, value);
        });
        add(line, b);
      }
      apart(line);
      break;
    }
    case Item::Chips: {
      set(i.key, i.value, false);
      GtkWidget *whole = box(GTK_ORIENTATION_VERTICAL, 6);
      if (!i.label.empty()) add(whole, label(i.label, "dim-label"));
      GtkWidget *wrap = wrapBox(8);
      auto chosen = std::make_shared<std::vector<std::string>>();
      for (const core::Choice &o : i.choices)
        if (("\n" + i.value + "\n").find("\n" + o.value + "\n") != std::string::npos) chosen->push_back(o.value);
      for (const core::Choice &o : i.choices)
        add(wrap, chip(o.label, o.colour, std::count(chosen->begin(), chosen->end(), o.value) > 0, alive_.guard([this, chosen, key = i.key, value = o.value](bool on) {
          chosen->erase(std::remove(chosen->begin(), chosen->end(), value), chosen->end());
          if (on) chosen->push_back(value);
          std::string all;
          for (const std::string &c : *chosen) all += (all.empty() ? "" : "\n") + c;
          set(key, all);
        })));
      add(whole, wrap);
      apart(whole);
      break;
    }
    case Item::Colours: {
      set(i.key, i.value, false);
      GtkWidget *wrap = wrapBox(12), *group = nullptr;
      css(wrap, "rd-colours");
      for (const core::Choice &o : i.choices) {
        GtkWidget *b = gtk_toggle_button_new();
        gtk_button_set_child(GTK_BUTTON(b), icon("check", 20));
        css(b, "rd-colour"), css(b, colourClass(o.colour).c_str());
        gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, o.label.empty() ? o.colour.c_str() : o.label.c_str(), -1);
        if (group) {
          gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(group));
        } else {
          group = b;
        }
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), o.value == i.value);
        follow(b, "toggled", [this, b, key = i.key, value = o.value] {
          if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))) set(key, value);
        });
        add(wrap, b);
      }
      apart(wrap);
      break;
    }
    case Item::Keys: {
      set(i.key, i.value, false);
      GtkWidget *l = label(i.label.empty() ? i.hint : i.label, nullptr, true);
      gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER), gtk_label_set_xalign(GTK_LABEL(l), 0.5);
      css(l, "card"), css(l, "rd-combination"), css(l, "empty", i.label.empty());
      GtkWidget *holder = adw_bin_new();  // as a label does not take the focus
      gtk_widget_set_focusable(holder, TRUE);
      adw_bin_set_child(ADW_BIN(holder), l);
      if (!first_) first_ = holder;
      // Before the dialog takes the arrows, Enter and the rest for itself.
      GtkEventController *k = gtk_event_controller_key_new();
      gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
      struct Wait {
        OpenDialog *dialog;
        core::Alive alive;
        GtkWidget *label;
        std::string key, hint;
        std::function<core::Choice(int, Item::Held)> typed;
      };
      auto *w = new Wait{this, {}, l, i.key, i.hint, i.typed};
      auto pressed = +[](GtkEventControllerKey *, guint value, guint code, GdkModifierType state, Wait *w) -> gboolean {
        if (value == GDK_KEY_Escape || (value == GDK_KEY_Tab && !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK)))) return FALSE;
        Item::Held held{bool(state & GDK_CONTROL_MASK), bool(state & GDK_ALT_MASK), bool(state & GDK_SHIFT_MASK), false};
        // The key being pressed is not yet in the state.
        if (value == GDK_KEY_Control_L || value == GDK_KEY_Control_R) held.ctrl = true;
        if (value == GDK_KEY_Alt_L || value == GDK_KEY_Meta_L || value == GDK_KEY_Alt_R) held.alt = true;
        if (value == GDK_KEY_Shift_L || value == GDK_KEY_Shift_R) held.shift = true;
        held.alt_graph = value == GDK_KEY_ISO_Level3_Shift;
        const core::Choice c = w->typed(int(code), held);
        gtk_label_set_text(GTK_LABEL(w->label), c.label.empty() ? w->hint.c_str() : c.label.c_str());
        css(w->label, "empty", c.label.empty());
        w->dialog->set(w->key, c.value);
        w->dialog->fit();
        return TRUE;
      };
      g_signal_connect_data(k, "key-pressed", G_CALLBACK(pressed), w, [](gpointer p, GClosure *) { delete static_cast<Wait *>(p); }, GConnectFlags(0));
      listens_ = k;
      apart(holder);
      break;
    }
  }
}

void Window::OpenDialog::press(const std::string &button) {
  timer_.stop();
  Window &w = window;
  const std::string tag = what.tag;
  const int now = serial;
  std::string result;
  if (what.answer) {
    auto answer = what.answer;
    core::json v = values_;
    result = answer(button, v);
  }
  // The answer may have closed this, or shown something else in its place.
  auto found = w.dialogs_.find(tag);
  if (found == w.dialogs_.end() || found->second.get() != this || serial != now) return;
  if (result.empty()) {
    w.closeDialog(tag);
  } else if (result == core::kBusy) {
    busy(true, "");
  } else {
    busy(false, result);
  }
}

void Window::OpenDialog::busy(bool on, const std::string &error) {
  gtk_widget_set_visible(spinner_, on);
  gtk_spinner_set_spinning(GTK_SPINNER(spinner_), on);
  for (auto &[id, b] : buttons_)
    if (id != "cancel") gtk_widget_set_sensitive(b, !on);
  gtk_label_set_text(GTK_LABEL(error_), error.c_str());
  gtk_widget_set_visible(error_, !error.empty());
  fit();
}

void Window::OpenDialog::close() {
  timer_.stop();
  adw_dialog_force_close(dialog);
  // libadwaita 1.5 leaves on the screen, for good, a dialog closed before its
  // first frame: one that lasts less than it takes to draw it.
  g_timeout_add_full(G_PRIORITY_DEFAULT, 300, [](gpointer d) -> gboolean {
    if (!gtk_widget_get_mapped(GTK_WIDGET(d))) return G_SOURCE_REMOVE;
    adw_dialog_force_close(ADW_DIALOG(d));
    return G_SOURCE_CONTINUE;
  }, g_object_ref(dialog), g_object_unref);
}

void Window::showDialog(const Dialog &d) {
  auto found = dialogs_.find(d.tag);
  if (found != dialogs_.end()) {
    found->second->show(d);
    return;
  }
  auto o = std::make_unique<OpenDialog>(*this, d);
  AdwDialog *dialog = o->dialog;
  dialogs_[d.tag] = std::move(o);
  adw_dialog_present(dialog, GTK_WIDGET(window_));
}

void Window::addItems(const std::string &tag, const std::vector<Item> &items) {
  auto found = dialogs_.find(tag);
  if (found != dialogs_.end()) found->second->more(items);
}

void Window::closeDialog(const std::string &tag) {
  auto found = dialogs_.find(tag);
  if (found == dialogs_.end()) return;
  std::unique_ptr<OpenDialog> o = std::move(found->second);
  dialogs_.erase(found);
  o->close();
  // It may be one of its own buttons that is being pressed.
  leaving_.push_back(std::move(o));
  core::post([this] { leaving_.clear(); });
}

void Window::dialogBusy(const std::string &tag, bool busy, const std::string &error) {
  auto found = dialogs_.find(tag);
  if (found != dialogs_.end()) found->second->busy(busy, error);
}
}  // namespace gtk
