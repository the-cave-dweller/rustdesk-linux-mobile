#include "Ui.h"

namespace gtk {
GtkWidget *chatView(core::Chat &chat, std::function<void(const std::string &)> say, std::function<void()> seen) {
  auto read = [&chat, seen = std::move(seen)] {
    if (!chat.unread) return;
    chat.unread = 0;
    if (seen) core::post(seen);
  };
  GtkWidget *all = box(GTK_ORIENTATION_VERTICAL);
  GtkWidget *list = box(GTK_ORIENTATION_VERTICAL, 6);
  css(list, "rd-chat");
  gtk_widget_set_valign(list, GTK_ALIGN_END);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
  gtk_widget_set_vexpand(scroll, TRUE);
  add(all, scroll);

  GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 6);
  css(bar, "rd-chat-bar");
  GtkWidget *entry = gtk_entry_new();
  gtk_widget_set_hexpand(entry, TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry), tr("Write a message").c_str());
  auto send = [entry, say = std::move(say)] {
    const std::string t = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (t.find_first_not_of(" \t\n") == std::string::npos) return;
    say(t);
    gtk_editable_set_text(GTK_EDITABLE(entry), "");
  };
  on(entry, "activate", send);
  GtkWidget *b = iconButton("send", tr("Send"), send);
  css(b, "accent");
  add(bar, entry), add(bar, b);
  add(all, bar);

  g_object_set_data(G_OBJECT(all), "entry", entry);

  auto shown = std::make_shared<size_t>(0);
  auto fill = [&chat, list, scroll, shown, read] {
    if (chat.messages.size() < *shown) removeAll(list), *shown = 0;
    for (; *shown < chat.messages.size(); ++*shown) {
      const auto &m = chat.messages[*shown];
      GtkWidget *bubble = box(GTK_ORIENTATION_VERTICAL, 2);
      css(bubble, "rd-bubble"), css(bubble, "mine", m.mine);
      gtk_widget_set_halign(bubble, m.mine ? GTK_ALIGN_END : GTK_ALIGN_START);
      GtkWidget *t = label(m.text, nullptr, true);
      gtk_label_set_selectable(GTK_LABEL(t), TRUE);
      gtk_label_set_max_width_chars(GTK_LABEL(t), 34);
      GDateTime *when = g_date_time_new_from_unix_local(m.when);
      char *time = g_date_time_format(when, "%H:%M");
      GtkWidget *clock = label(time, "rd-time");
      gtk_label_set_xalign(GTK_LABEL(clock), 1);
      g_free(time), g_date_time_unref(when);
      add(bubble, t), add(bubble, clock);
      add(list, bubble);
    }
    if (gtk_widget_get_mapped(list)) read();
    // To the end, once the new one has its height.
    core::post([scroll = GTK_WIDGET(g_object_ref(scroll))] {
      GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
      gtk_adjustment_set_value(a, gtk_adjustment_get_upper(a));
      g_object_unref(scroll);
    });
  };
  fill();
  on(list, "map", read);
  const int listener = chat.changed.connect(fill);
  atEnd(all, [&chat, listener] { chat.changed.disconnect(listener); });
  return all;
}

namespace {
int chosen = 0;  // the client whose conversation is shown
core::Signal choice;
}  // namespace

void Window::openChat(int client) {
  chosen = client;
  choice();
  show("chat");
}

/// The conversations with who controls this device.
GtkWidget *chatPage(Window &w) {
  auto &sharing = w.app().sharing;
  GtkWidget *all = box(GTK_ORIENTATION_VERTICAL);
  auto shown = std::make_shared<std::shared_ptr<core::Chat>>();  // keeps it while its widgets live
  auto state = std::make_shared<std::string>("\x01");
  auto fill = [&sharing, all, shown, state] {
    std::vector<const core::Client *> with;
    for (const auto &c : sharing.clients)
      if (c.accepted && !c.files && !c.terminal) with.push_back(&c);
    const core::Client *now = with.empty() ? nullptr : with.back();
    for (const auto *c : with)
      if (c->id == chosen) now = c;
    std::string key = now ? std::to_string(now->id) : "";
    for (const auto *c : with) key += "," + std::to_string(c->id) + (c->gone ? "x" : "") + (c != now && c->chat->unread ? "*" : "");
    if (key == *state) return;
    *state = key;
    removeAll(all);
    if (!now) {
      GtkWidget *empty = adw_status_page_new();
      adw_status_page_set_icon_name(ADW_STATUS_PAGE(empty), iconName("chat").c_str());
      adw_status_page_set_title(ADW_STATUS_PAGE(empty), tr("Chat").c_str());
      adw_status_page_set_description(ADW_STATUS_PAGE(empty), tr("Empty").c_str());
      gtk_widget_set_vexpand(empty, TRUE);
      add(all, empty);
      shown->reset();
      return;
    }
    GtkWidget *head = gtk_button_new(), *inside = box(GTK_ORIENTATION_HORIZONTAL, 10);
    css(head, "flat"), css(head, "rd-chat-head");
    add(inside, adw_avatar_new(32, now->name.c_str(), TRUE));
    GtkWidget *name = label(now->name + "  " + core::formatId(now->peer), "heading");
    gtk_widget_set_hexpand(name, TRUE);
    add(inside, name);
    GtkWidget *dot = box(GTK_ORIENTATION_HORIZONTAL);
    css(dot, "rd-dot"), css(dot, "on", !now->gone);
    gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
    add(inside, dot);
    if (with.size() > 1) add(inside, icon("expand_more", 22));
    gtk_button_set_child(GTK_BUTTON(head), inside);
    on(head, "clicked", [&sharing, head] {
      core::Menu m;
      for (const auto &c : sharing.clients)
        if (c.accepted && !c.files && !c.terminal)
          m.push_back({c.name + " " + core::formatId(c.peer) + (c.chat->unread ? " (" + std::to_string(c.chat->unread) + ")" : ""), "",
                       [id = c.id] { chosen = id, choice(); }});
      if (m.size() > 1) popMenu(head, m);
    });
    add(all, head);
    auto keep = now->chat;
    GtkWidget *view = chatView(*keep, [&sharing, id = now->id](const std::string &t) { sharing.say(id, t); }, [&sharing] { sharing.changed(); });
    gtk_widget_set_vexpand(view, TRUE);
    add(all, view);
    *shown = keep;
  };
  fill();
  const int a = sharing.changed.connect(fill), b = choice.connect(fill);
  atEnd(all, [&sharing, a, b, shown] { sharing.changed.disconnect(a), choice.disconnect(b); });
  return all;
}
}  // namespace gtk
