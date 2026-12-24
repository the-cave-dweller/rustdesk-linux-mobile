#include "Keyboard.h"

namespace gtk {
Keyboard::Keyboard(GtkWidget *widget, GtkInputPurpose purpose, Actions actions) : widget_(widget), actions_(std::move(actions)) {
  context_ = gtk_im_multicontext_new();
  g_object_set(context_, "input-purpose", purpose, "input-hints",
               GtkInputHints(GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_LOWERCASE | GTK_INPUT_HINT_PRIVATE), nullptr);
  gtk_im_context_set_use_preedit(context_, FALSE);
  g_signal_connect(context_, "commit", G_CALLBACK(+[](GtkIMContext *, const char *text, Keyboard *k) { k->actions_.text(text); }), this);
  // A keyboard that corrects words takes letters back before it writes again.
  g_signal_connect(context_, "delete-surrounding", G_CALLBACK(+[](GtkIMContext *, int offset, int count, Keyboard *k) -> gboolean {
    if (offset >= 0) return FALSE;
    for (int i = 0; i < std::min(count, 200); ++i) k->actions_.named("BackSpace");
    return TRUE;
  }), this);
  g_signal_connect(widget, "realize", G_CALLBACK(+[](GtkWidget *w, GtkIMContext *c) { gtk_im_context_set_client_widget(c, w); }), context_);
  g_signal_connect(widget, "unrealize", G_CALLBACK(+[](GtkWidget *, GtkIMContext *c) { gtk_im_context_set_client_widget(c, nullptr); }), context_);

  GtkEventController *keys = gtk_event_controller_key_new();
  g_signal_connect(keys, "key-pressed", G_CALLBACK(+[](GtkEventControllerKey *c, guint v, guint code, GdkModifierType s, Keyboard *k) -> gboolean {
    return k->key(gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c)), v, code, s, true);
  }), this);
  g_signal_connect(keys, "key-released", G_CALLBACK(+[](GtkEventControllerKey *c, guint v, guint code, GdkModifierType s, Keyboard *k) {
    k->key(gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c)), v, code, s, false);
  }), this);
  gtk_widget_add_controller(widget, keys);
}

Keyboard::~Keyboard() {
  show(false);
  g_signal_handlers_disconnect_by_data(widget_, context_);
  g_signal_handlers_disconnect_by_data(context_, this);
  gtk_im_context_set_client_widget(context_, nullptr);
  g_object_unref(context_);
}

void Keyboard::show(bool on) {
  if (on) {
    gtk_widget_grab_focus(widget_);
    // Again even when it was shown: the person may have put it away by hand.
    if (shown_) gtk_im_context_focus_out(context_);
    gtk_im_context_focus_in(context_);
#if GTK_CHECK_VERSION(4, 18, 0)
    gtk_im_context_activate_osk(context_, nullptr);
#endif
  } else if (shown_) {
    gtk_im_context_reset(context_);
    gtk_im_context_focus_out(context_);
  }
  shown_ = on;
}

bool Keyboard::key(GdkEvent *event, guint keyval, guint code, GdkModifierType state, bool down) {
  if (!shown_) return actions_.real(keyval, code, state, down);
  // While the keyboard of the phone is asked for, its keys come by their
  // meaning: their codes belong to a layout of its own.
  if (event && gtk_im_context_filter_keypress(context_, event)) return true;
  if (!down) return false;
  const gunichar c = gdk_keyval_to_unicode(keyval);
  if (c >= 32 && c != 127 && !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) {
    char s[7] = "";
    g_unichar_to_utf8(c, s);
    actions_.text(s);
    return true;
  }
  if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK)) return actions_.real(keyval, code, state, down);
  const char *name = gdk_keyval_name(keyval);
  if (!name || g_str_has_prefix(name, "Shift") || g_str_has_suffix(name, "_Lock")) return false;
  actions_.named(name);
  return true;
}
}  // namespace gtk
