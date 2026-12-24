// The first page: the id to connect to, and the lists of devices.
#include "Ui.h"

namespace gtk {
namespace {
using core::Device;
using core::Peers;

GtkWidget *tile(const Device &d) {
  GtkWidget *w = icon(d.platformIcon(), 26);
  gtk_widget_set_size_request(w, 48, 48);
  css(w, "rd-platform");
  css(w, colourClass(d.colour()).c_str());
  return w;
}

struct State {
  GtkWidget *text, *clear, *go, *list, *stack, *empty, *empty_label, *search, *tabs[Peers::kTabs], *title, *popover, *suggestions, *book, *book_name, *chips;
  int listener = 0;
  bool writing = false;
  std::string chips_shown;
};
}  // namespace

GtkWidget *connectionPage(Window &w) {
  core::App &app = w.app();
  Peers &peers = app.peers;
  auto s = std::make_shared<State>();

  GtkWidget *page = box(GTK_ORIENTATION_VERTICAL, 8);
  css(page, "rd-page");

  // The id.
  GtkWidget *card = box(GTK_ORIENTATION_HORIZONTAL, 4);
  css(card, "card"), css(card, "rd-id");
  GtkWidget *field = box(GTK_ORIENTATION_VERTICAL);
  gtk_widget_set_hexpand(field, TRUE);
  add(field, label(tr("Remote ID"), "rd-id-label"));
  s->text = gtk_text_new();
  css(s->text, "rd-id-text");
  gtk_text_set_input_hints(GTK_TEXT(s->text), GtkInputHints(GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_LOWERCASE | GTK_INPUT_HINT_NO_EMOJI));
  gtk_accessible_update_property(GTK_ACCESSIBLE(s->text), GTK_ACCESSIBLE_PROPERTY_LABEL, tr("Remote ID").c_str(), -1);
  add(field, s->text);
  add(card, field);
  s->clear = iconButton("clear", tr("Clear"), [s] { gtk_editable_set_text(GTK_EDITABLE(s->text), ""), gtk_widget_grab_focus(s->text); });
  add(card, s->clear);
  auto connect = [s, &app] {
    const std::string id = gtk_editable_get_text(GTK_EDITABLE(s->text));
    gtk_popover_popdown(GTK_POPOVER(s->popover));
    gtk_root_set_focus(gtk_widget_get_root(s->text), nullptr);  // puts the keyboard away
    app.connect(id);
  };
  s->go = iconButton("go", tr("Connect"), connect);
  css(s->go, "rd-go");
  gtk_image_set_pixel_size(GTK_IMAGE(gtk_button_get_child(GTK_BUTTON(s->go))), 34);
  add(card, s->go);
  add(page, card);

  // What is already known with those letters.
  s->popover = gtk_popover_new();
  gtk_popover_set_autohide(GTK_POPOVER(s->popover), FALSE);
  gtk_popover_set_has_arrow(GTK_POPOVER(s->popover), FALSE);
  gtk_widget_set_can_focus(s->popover, FALSE);
  css(s->popover, "menu"), css(s->popover, "rd-menu");
  s->suggestions = box(GTK_ORIENTATION_VERTICAL);
  gtk_popover_set_child(GTK_POPOVER(s->popover), s->suggestions);
  gtk_widget_set_parent(s->popover, field);
  g_signal_connect(field, "destroy", G_CALLBACK(+[](GtkWidget *, GtkWidget *popover) { gtk_widget_unparent(popover); }), s->popover);

  on(s->text, "activate", connect);
  on(s->text, "changed", [s, &peers] {
    const std::string now = gtk_editable_get_text(GTK_EDITABLE(s->text));
    gtk_widget_set_visible(s->clear, !now.empty());
    if (s->writing) return;
    // The spaces of the number are put while it is written.
    const std::string shown = core::formatId(now);
    if (shown != now && gtk_editable_get_position(GTK_EDITABLE(s->text)) == int(g_utf8_strlen(now.c_str(), -1))) {
      core::post([s, shown, now, alive = GTK_WIDGET(g_object_ref(s->text))] {
        if (gtk_widget_get_root(alive) && now == gtk_editable_get_text(GTK_EDITABLE(alive))) {
          s->writing = true;
          gtk_editable_set_text(GTK_EDITABLE(alive), shown.c_str());
          gtk_editable_set_position(GTK_EDITABLE(alive), -1);
          s->writing = false;
        }
        g_object_unref(alive);
      });
    }
    removeAll(s->suggestions);
    const auto found = gtk_widget_has_focus(s->text) ? peers.suggestions(now) : std::vector<Device>();
    for (const Device &d : found) {
      GtkWidget *b = gtk_button_new();
      css(b, "flat");
      GtkWidget *lines = box(GTK_ORIENTATION_VERTICAL);
      add(lines, label(d.name())), add(lines, label(d.detail(), "caption"));
      gtk_button_set_child(GTK_BUTTON(b), lines);
      gtk_widget_set_can_focus(b, FALSE);
      on(b, "clicked", [s, id = d.id] {
        s->writing = true;
        gtk_editable_set_text(GTK_EDITABLE(s->text), core::formatId(id).c_str());
        s->writing = false;
        gtk_editable_set_position(GTK_EDITABLE(s->text), -1);
        gtk_popover_popdown(GTK_POPOVER(s->popover));
      });
      add(s->suggestions, b);
    }
    if (found.empty()) {
      gtk_popover_popdown(GTK_POPOVER(s->popover));
    } else {
      gtk_popover_popup(GTK_POPOVER(s->popover));
    }
  });
  on(s->text, "notify::has-focus", [s] {
    if (!gtk_widget_has_focus(s->text)) gtk_popover_popdown(GTK_POPOVER(s->popover));
  });

  // The lists.
  GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 2);
  css(bar, "rd-tabs");
  for (int i = 0; i < Peers::kTabs; ++i) {
    s->tabs[i] = gtk_toggle_button_new();
    gtk_button_set_child(GTK_BUTTON(s->tabs[i]), icon(Peers::icon(i), 22));
    css(s->tabs[i], "flat"), css(s->tabs[i], "rd-icon");
    if (i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(s->tabs[i]), GTK_TOGGLE_BUTTON(s->tabs[0]));
    gtk_widget_set_tooltip_text(s->tabs[i], tr(Peers::title(i)).c_str());
    gtk_accessible_update_property(GTK_ACCESSIBLE(s->tabs[i]), GTK_ACCESSIBLE_PROPERTY_LABEL, tr(Peers::title(i)).c_str(), -1);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->tabs[i]), i == peers.tab());
    on(s->tabs[i], "toggled", [s, i, &peers] {
      if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(s->tabs[i]))) peers.show(Peers::Tab(i));
    });
    add(bar, s->tabs[i]);
  }
  GtkWidget *gap = box(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_hexpand(gap, TRUE);
  add(bar, gap);
  s->search = gtk_search_entry_new();
  gtk_widget_set_visible(s->search, FALSE);
  add(bar, iconButton("search", tr("Search ID"), [s] {
    const bool on = !gtk_widget_get_visible(s->search);
    gtk_widget_set_visible(s->search, on);
    if (on) {
      gtk_widget_grab_focus(s->search);
    } else {
      gtk_editable_set_text(GTK_EDITABLE(s->search), "");
    }
  }));
  add(bar, menuButton("more", tr("More"), [&peers] { return peers.listMenu(); }));
  add(page, bar);
  gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(s->search), 150);
  on(s->search, "search-changed", [s, &peers] { peers.search = gtk_editable_get_text(GTK_EDITABLE(s->search)), peers.changed(); });
  add(page, s->search);
  s->title = label("", "rd-section");
  add(page, s->title);

  // Which address book, and its tags.
  auto &books = app.books;
  s->book = box(GTK_ORIENTATION_VERTICAL, 6);
  css(s->book, "card"), css(s->book, "rd-book");
  GtkWidget *head = box(GTK_ORIENTATION_HORIZONTAL);
  GtkWidget *which = gtk_button_new(), *inside_which = box(GTK_ORIENTATION_HORIZONTAL, 6);
  css(which, "flat");
  s->book_name = label("", "heading");
  add(inside_which, s->book_name), add(inside_which, icon("expand_more", 20));
  gtk_button_set_child(GTK_BUTTON(which), inside_which);
  on(which, "clicked", [which, &books] { popMenu(which, books.books()); });
  add(head, which);
  GtkWidget *space = box(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_hexpand(space, TRUE);
  add(head, space);
  add(head, menuButton("more", tr("Tags"), [&books] { return books.menu(); }));
  add(s->book, head);
  s->chips = wrapBox(6);
  GtkWidget *few = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(few), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(few), TRUE);
  gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(few), 116);
  css(few, "rd-few");
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(few), s->chips);
  add(s->book, few);
  add(page, s->book);

  s->stack = gtk_stack_new();
  gtk_widget_set_vexpand(s->stack, TRUE);
  s->list = box(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_bottom(s->list, 16);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), s->list);
  gtk_stack_add_named(GTK_STACK(s->stack), scroll, "list");
  s->empty = box(GTK_ORIENTATION_VERTICAL, 16);
  css(s->empty, "rd-empty");
  gtk_widget_set_valign(s->empty, GTK_ALIGN_CENTER);
  gtk_stack_add_named(GTK_STACK(s->stack), s->empty, "empty");
  add(page, s->stack);

  auto fill = [s, &peers, &app] {
    const int tab = peers.tab();
    gtk_label_set_text(GTK_LABEL(s->title), tr(Peers::title(tab)).c_str());
    const bool account = tab == Peers::AddressBook || tab == Peers::Accessible;
    core::Book *book = tab == Peers::AddressBook && app.account.in() ? app.books.now() : nullptr;
    gtk_widget_set_visible(s->book, book != nullptr);
    if (book) {
      gtk_label_set_text(GTK_LABEL(s->book_name), book->title().c_str());
      // Only made again when they are others, as one of them may be pressed.
      std::string chips;
      const auto now = app.books.chips();
      for (const core::Chip &c : now) chips += c.name + "\t" + c.label + c.colour + (c.on ? "1" : "0") + (c.menu ? "m" : "") + "\n";
      if (chips != s->chips_shown) {
        s->chips_shown = chips;
        removeAll(s->chips);
        for (const core::Chip &c : now)
          add(s->chips, chip(c.label, c.colour, c.on, [&app, name = c.name](bool) { core::post([&app, name] { app.books.toggle(name); }); },
                             c.menu ? std::function<void(GtkWidget *)>([&app, name = c.name](GtkWidget *from) { popMenu(from, app.books.tagMenu(name)); }) : nullptr));
      }
    }
    const auto devices = peers.list();
    if (devices.empty()) {
      removeAll(s->empty);
      if (account && peers.loading()) {
        GtkWidget *spinner = gtk_spinner_new();
        gtk_spinner_start(GTK_SPINNER(spinner));
        gtk_widget_set_size_request(spinner, 32, 32);
        add(s->empty, spinner);
      } else {
        add(s->empty, icon(Peers::icon(tab), 56));
        const std::string why = account && !app.account.in() ? "" : account && !peers.error().empty() ? peers.error()
                              : tr(peers.search.empty() ? Peers::emptyText(tab) : "Empty");
        GtkWidget *l = label(why, nullptr, true);
        gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        gtk_label_set_xalign(GTK_LABEL(l), 0.5);
        if (!why.empty()) add(s->empty, l);
        if (account && !app.account.in()) {
          GtkWidget *b = gtk_button_new_with_label(tr("Login").c_str());
          css(b, "pill"), css(b, "suggested-action");
          gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
          on(b, "clicked", [&app] { app.account.askLogin(); });
          add(s->empty, b);
        }
      }
      gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "empty");
      return;
    }
    gtk_stack_set_visible_child_name(GTK_STACK(s->stack), "list");
    removeAll(s->list);
    for (const Device &d : devices) {
      GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 0);
      css(row, "card"), css(row, "rd-device");
      GtkWidget *open = gtk_button_new();
      css(open, "flat"), css(open, "rd-device-open");
      gtk_widget_set_hexpand(open, TRUE);
      GtkWidget *inside = box(GTK_ORIENTATION_HORIZONTAL, 12);
      add(inside, tile(d));
      GtkWidget *lines = box(GTK_ORIENTATION_VERTICAL, 2);
      gtk_widget_set_valign(lines, GTK_ALIGN_CENTER);
      GtkWidget *first = box(GTK_ORIENTATION_HORIZONTAL, 6);
      GtkWidget *dot = box(GTK_ORIENTATION_HORIZONTAL);
      css(dot, "rd-dot"), css(dot, "on", d.online);
      gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
      add(first, dot), add(first, label(d.name(), "heading"));
      add(lines, first);
      if (!d.about().empty()) add(lines, label(d.about(), "rd-detail"));
      add(inside, lines);
      gtk_button_set_child(GTK_BUTTON(open), inside);
      on(open, "clicked", [&peers, d] { peers.open(d); });
      add(row, open);
      add(row, menuButton("more", tr("More"), [&peers, d] { return peers.menu(d); }));
      add(s->list, row);
    }
  };
  s->listener = peers.changed.connect(fill);
  atEnd(page, [s, &peers] { peers.changed.disconnect(s->listener); });

  gtk_editable_set_text(GTK_EDITABLE(s->text), core::formatId(app.lastId()).c_str());
  gtk_widget_set_visible(s->clear, !app.lastId().empty());
  fill();
  peers.show(peers.tab());

  GtkWidget *clamp = adw_clamp_new();
  adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 640);
  adw_clamp_set_child(ADW_CLAMP(clamp), page);
  return clamp;
}
}  // namespace gtk
