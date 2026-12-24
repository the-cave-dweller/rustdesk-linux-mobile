// "Share screen": this device's id and password, who is connected, what they may do.
#include "Ui.h"

namespace gtk {
namespace {
GtkWidget *card(GtkWidget *to, const std::string &title, const char *pic = nullptr, const char *pic_css = nullptr) {
  GtkWidget *c = box(GTK_ORIENTATION_VERTICAL, 8);
  css(c, "card"), css(c, "rd-card");
  GtkWidget *head = box(GTK_ORIENTATION_HORIZONTAL, 10);
  if (pic) {
    GtkWidget *i = icon(pic, 22);
    if (pic_css) css(i, pic_css);
    add(head, i);
  }
  add(head, label(title, "title-4", true));
  add(c, head);
  add(to, c);
  return c;
}

GtkWidget *pictureButton(const char *pic, const std::string &text, const char *style, std::function<void()> run) {
  GtkWidget *b = gtk_button_new(), *in = box(GTK_ORIENTATION_HORIZONTAL, 8);
  add(in, icon(pic, 20)), add(in, gtk_label_new(text.c_str()));
  gtk_button_set_child(GTK_BUTTON(b), in);
  if (style) css(b, style);
  gtk_widget_set_halign(b, GTK_ALIGN_START);
  on(b, "clicked", std::move(run));
  return b;
}
}  // namespace

GtkWidget *sharePage(Window &w) {
  auto &sharing = w.app().sharing;
  GtkWidget *page = box(GTK_ORIENTATION_VERTICAL, 12);
  css(page, "rd-page");
  GtkWidget *mine = box(GTK_ORIENTATION_VERTICAL), *people = box(GTK_ORIENTATION_VERTICAL, 12), *allowed = box(GTK_ORIENTATION_VERTICAL);
  add(page, mine), add(page, people), add(page, allowed);

  auto fill = [&w, &sharing, mine, people, allowed] {
    removeAll(mine);
    if (!sharing.serviceOn()) {
      GtkWidget *c = card(mine, tr("Service is not running"), "warning", "error");
      add(c, label(tr("android_start_service_tip"), "dim-label", true));
      add(c, pictureButton("play", tr("Start service"), "suggested-action", [&sharing] { sharing.askToggleService(); }));
    } else {
      GtkWidget *c = card(mine, tr("Your Device"));
      auto line = [&](const char *pic, const std::string &name) {
        GtkWidget *l = box(GTK_ORIENTATION_HORIZONTAL, 14);
        GtkWidget *i = icon(pic, 24);
        css(i, "dim-label");
        add(l, i), add(l, label(name, "rd-field"));
        add(c, l);
      };
      auto value = [&](const std::string &text, bool copies, bool renews) {
        GtkWidget *l = box(GTK_ORIENTATION_HORIZONTAL, 2);
        css(l, "rd-value");
        GtkWidget *v = label(text, "rd-big");
        gtk_widget_set_hexpand(v, TRUE);
        add(l, v);
        if (renews) add(l, iconButton("refresh", tr("Refresh"), [&sharing] { sharing.newPassword(); }));
        if (copies) add(l, iconButton("copy", tr("Copy"), [&w, text] { w.copy(core::plainId(text)), w.toast(tr("Copied")); }));
        add(c, l);
      };
      line("id", tr("ID"));
      value(sharing.id().empty() ? tr("Generating ...") : core::formatId(sharing.id()), !sharing.id().empty(), false);
      line("lock", tr("One-time Password"));
      const bool has = sharing.password() != "-";
      value(sharing.password(), has, has);
      GtkWidget *state = box(GTK_ORIENTATION_HORIZONTAL, 14);
      if (sharing.status() == 0) {
        GtkWidget *spinner = gtk_spinner_new();
        gtk_spinner_start(GTK_SPINNER(spinner));
        gtk_widget_set_size_request(spinner, 22, 22);
        add(state, spinner);
      } else {
        GtkWidget *i = icon(sharing.status() > 0 ? "check" : "warning", 24);
        css(i, sharing.status() > 0 ? "success" : "error");
        add(state, i);
      }
      add(state, label(tr(sharing.status() > 0 ? "Ready" : sharing.status() == 0 ? "connecting_status" : "not_ready_status"), nullptr, true));
      add(c, state);
    }

    removeAll(people);
    for (const core::Client &p : sharing.clients) {
      GtkWidget *c = card(people, tr(p.kind()), p.files ? "folder" : p.camera ? "camera" : p.terminal ? "terminal" : "share");
      GtkWidget *who = box(GTK_ORIENTATION_HORIZONTAL, 12);
      add(who, adw_avatar_new(44, p.name.c_str(), TRUE));
      GtkWidget *lines = box(GTK_ORIENTATION_VERTICAL, 2);
      gtk_widget_set_valign(lines, GTK_ALIGN_CENTER);
      gtk_widget_set_hexpand(lines, TRUE);
      add(lines, label(p.name, "heading")), add(lines, label(core::formatId(p.peer), "dim-label"));
      add(who, lines);
      if (p.accepted && !p.files && !p.terminal) {
        GtkWidget *chat = iconButton("message", tr("Chat"), [&w, id = p.id] { w.openChat(id); });
        css(chat, "accent", p.chat->unread > 0);
        add(who, chat);
      }
      add(c, who);
      GtkWidget *buttons = box(GTK_ORIENTATION_HORIZONTAL, 8);
      gtk_widget_set_halign(buttons, GTK_ALIGN_END);
      if (p.gone) {
        add(c, label(tr("Disconnected"), "dim-label"));
        add(buttons, pictureButton("close", tr("Close"), nullptr, [&sharing, id = p.id] { sharing.disconnect(id); }));
      } else if (p.accepted) {
        if (p.in_call) add(buttons, pictureButton("call_end", tr("Stop"), "destructive-action", [&sharing, id = p.id] { sharing.endCall(id); }));
        add(buttons, pictureButton("close", tr("Disconnect"), "destructive-action", [&sharing, id = p.id] { sharing.disconnect(id); }));
      } else {
        add(c, label(tr("android_new_connection_tip"), nullptr, true));
        add(buttons, pictureButton("close", tr("Dismiss"), nullptr, [&sharing, id = p.id] { sharing.accept(id, false); }));
        if (sharing.mayAccept()) add(buttons, pictureButton("check", tr("Accept"), "suggested-action", [&sharing, id = p.id] { sharing.accept(id, true); }));
      }
      if (p.call_waiting && !p.in_call) {
        add(c, label(tr("android_new_voice_call_tip"), nullptr, true));
        add(buttons, pictureButton("call", tr("Accept"), "suggested-action", [&sharing, id = p.id] { sharing.answerCall(id, true); }));
      }
      add(c, buttons);
    }

    removeAll(allowed);
    GtkWidget *c = card(allowed, tr("Permissions"));
    if (sharing.serviceOn())
      add(c, pictureButton("stop", tr("Stop service"), "destructive-action", [&sharing] { sharing.askToggleService(); }));
    for (const core::Permission &p : sharing.permissions()) {
      GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 12);
      css(row, "rd-permission");
      GtkWidget *name = label(p.title, nullptr, true);
      gtk_widget_set_hexpand(name, TRUE);
      GtkWidget *s = gtk_switch_new();
      gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
      gtk_switch_set_active(GTK_SWITCH(s), p.on);
      gtk_widget_set_sensitive(s, !p.fixed);
      gtk_accessible_update_property(GTK_ACCESSIBLE(s), GTK_ACCESSIBLE_PROPERTY_LABEL, p.title.c_str(), -1);
      on(s, "notify::active", [&sharing, s, key = p.key] {
        const bool now = gtk_switch_get_active(GTK_SWITCH(s));
        core::post([&sharing, key, now] { sharing.setPermission(key, now); });
      });
      add(row, name), add(row, s);
      add(c, row);
    }
  };
  fill();
  const int listener = sharing.changed.connect(fill);
  atEnd(page, [&sharing, listener] { sharing.changed.disconnect(listener); });

  GtkWidget *clamp = adw_clamp_new();
  adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 640);
  adw_clamp_set_child(ADW_CLAMP(clamp), page);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), clamp);
  return scroll;
}
}  // namespace gtk
