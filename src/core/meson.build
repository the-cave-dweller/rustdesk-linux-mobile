core_deps = [
  dependency('gio-unix-2.0', version: '>= 2.70'),
  dependency('nlohmann_json', version: '>= 3.10'),
  dependency('vterm', version: '>= 0.2'),
  dependency('threads'),
  dependency('gstreamer-app-1.0', version: '>= 1.20'),
  dependency('gstreamer-video-1.0'),
  dependency('zbar'),
]
core_inc = include_directories('.', '../../include')
core_args = ['-DAPP_ID="@0@"'.format(app_id), '-DRUSTDESK_MOBILE_VERSION="@0@"'.format(meson.project_version())]

# Everything but the drawing: both interfaces are built on it.
core_lib = static_library('core',
  'Account.cpp', 'AddressBook.cpp', 'App.cpp', 'Backend.cpp', 'Canvas.cpp', 'Chat.cpp', 'Files.cpp', 'FilesPage.cpp', 'Gestures.cpp', 'Http.cpp', 'Keys.cpp', 'Model.cpp', 'Options.cpp',
  'Peers.cpp', 'Scanner.cpp', 'Session.cpp', 'Settings.cpp', 'Sharing.cpp', 'Shortcuts.cpp', 'Terminal.cpp', 'Texts.cpp', 'Timer.cpp', 'VirtualMouse.cpp',
  include_directories: core_inc,
  dependencies: core_deps,
  cpp_args: core_args,
)
core_dep = declare_dependency(
  link_with: core_lib,
  include_directories: core_inc,
  dependencies: core_deps + rustdesk_dep,
  compile_args: core_args,
)
