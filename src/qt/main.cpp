// RustDesk for phones, with Qt 6 Quick.
#include <gio/gio.h>
#include <glib-unix.h>
#include <unistd.h>

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <clocale>
#include <csignal>

#include "Bridge.h"
#include "CameraView.h"
#include "Icons.h"
#include "RemoteScreen.h"
#include "TerminalView.h"
#include "rustdesk_core.h"

namespace {
std::unique_ptr<Bridge> bridge;

int commandLine(GApplication *, GApplicationCommandLine *line, gpointer) {
  int count = 0;
  char **words = g_application_command_line_get_arguments(line, &count);
  const std::vector<std::string> arguments(words + 1, words + count);
  g_strfreev(words);
  if (!bridge) return 0;
  bridge->bringForward();
  if (!arguments.empty()) bridge->core().openArguments(arguments);
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  std::setlocale(LC_ALL, "");
  // RustDesk runs itself for its service, its server and its commands.
  if (!rustdesk_core_main()) return 0;
  const bool manager = argc > 1 && std::string(argv[1]) == "--cm";

  // One program at a time: a second one hands its arguments to the first.
  GApplication *single = g_application_new(manager ? APP_ID ".Manager" : APP_ID, G_APPLICATION_HANDLES_COMMAND_LINE);
  g_signal_connect(single, "command-line", G_CALLBACK(commandLine), nullptr);
  if (g_application_register(single, nullptr, nullptr) && g_application_get_is_remote(single)) return g_application_run(single, argc, argv);

  // The core lives in the loop of GLib, which Qt runs.
  qunsetenv("QT_NO_GLIB");
  QGuiApplication::setApplicationName("RustDesk");
  QGuiApplication::setDesktopFileName(APP_ID);
  QGuiApplication app(argc, argv);
  QGuiApplication::setQuitOnLastWindowClosed(false);
  QGuiApplication::setWindowIcon(QIcon::fromTheme(APP_ID));
  // The core reads and writes numbers with a point.
  std::setlocale(LC_NUMERIC, "C");
  QQuickStyle::setStyle("Material");
  qmlRegisterType<RemoteScreen>("RustDesk", 1, 0, "RemoteScreen");
  qmlRegisterType<CameraView>("RustDesk", 1, 0, "CameraView");
  qmlRegisterType<TerminalView>("RustDesk", 1, 0, "TerminalView");
  qmlRegisterUncreatableType<SessionBridge>("RustDesk", 1, 0, "SessionBridge", "made by the core");

  bridge = std::make_unique<Bridge>(manager);
  int status = 1;
  {
    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new Icons);
    engine.addImageProvider("code", new Codes);
    engine.addImageProvider("drawing", new Drawings);
    engine.rootContext()->setContextProperty("app", bridge.get());
    engine.load(QUrl("qrc:/qml/Main.qml"));
    if (!engine.rootObjects().isEmpty()) {
      bridge->setWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));
      for (int s : {SIGTERM, SIGINT}) g_unix_signal_add(s, [](gpointer) -> gboolean { return QCoreApplication::exit(), G_SOURCE_REMOVE; }, nullptr);
      if (!manager && argc > 1) bridge->core().openArguments({argv + 1, argv + argc});
      status = QGuiApplication::exec();
    }
  }
  bridge.reset();
  g_object_unref(single);
  // The threads of the core do not end by themselves.
  fflush(nullptr);
  _exit(status);
}
