// RustDesk for phones, with GTK 4 and libadwaita.
#include <clocale>
#include <csignal>

#include <glib-unix.h>
#include <unistd.h>

#include "Ui.h"
#include "DroidVideo.h"
#include "rustdesk_core.h"

namespace {
struct Program {
  AdwApplication *application = nullptr;
  std::unique_ptr<gtk::Window> window;
  bool manager = false;
};

void prepareStyle() {
  GtkCssProvider *p = gtk_css_provider_new();
  gtk_css_provider_load_from_resource(p, "/rustdesk/style.css");
  gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(p);
  gtk_icon_theme_add_resource_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), "/rustdesk/icons");
}

int commandLine(GApplication *, GApplicationCommandLine *line, Program *p) {
  int count = 0;
  char **words = g_application_command_line_get_arguments(line, &count);
  std::vector<std::string> arguments(words + 1, words + count);
  g_strfreev(words);
  if (!p->window) {
    prepareStyle();
    p->window = std::make_unique<gtk::Window>(p->application, p->manager);
  }
  p->window->present();
  if (!p->manager && !arguments.empty()) p->window->app().openArguments(arguments);
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  std::setlocale(LC_ALL, "");
  if (droidVideoEnabled()) g_setenv("GSK_RENDERER", "gl", FALSE);
  // RustDesk runs itself for its service, its server and its commands.
  if (!rustdesk_core_main()) return 0;
  // The core reads and writes numbers with a point.
  std::setlocale(LC_NUMERIC, "C");
  gtk_disable_setlocale();

  Program p;
  p.manager = argc > 1 && std::string(argv[1]) == "--cm";
  p.application = adw_application_new(p.manager ? APP_ID ".Manager" : APP_ID, G_APPLICATION_HANDLES_COMMAND_LINE);
  g_signal_connect(p.application, "command-line", G_CALLBACK(commandLine), &p);
  // The window may be hidden while someone is connected.
  g_application_hold(G_APPLICATION(p.application));
  for (int s : {SIGTERM, SIGINT})
    g_unix_signal_add(s, [](gpointer a) -> gboolean { return g_application_quit(G_APPLICATION(a)), G_SOURCE_REMOVE; }, p.application);
  const int status = g_application_run(G_APPLICATION(p.application), argc, argv);
  p.window.reset();
  g_object_unref(p.application);
  // The threads of the core do not end by themselves.
  fflush(nullptr);
  _exit(status);
}
