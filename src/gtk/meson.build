executable(program,
  'main.cpp', 'ChatPage.cpp', 'ConnectionPage.cpp', 'Dialogs.cpp', 'DroidVideo.cpp', 'FilesPage.cpp', 'Keyboard.cpp', 'RemotePage.cpp', 'ScanPage.cpp',
  'SettingsPage.cpp', 'SharePage.cpp', 'TerminalPage.cpp', 'Widgets.cpp', 'Window.cpp',
  gtk_resources,
  dependencies: [
    core_dep,
    dependency('gtk4', version: '>= 4.14'),
    dependency('libadwaita-1', version: '>= 1.5'),
    dependency('libqrencode'),
    dependency('epoxy'),
    meson.get_compiler('cpp').find_library('dl'),
  ],
  # Nothing newer than what Debian 13 has may slip in unnoticed.
  cpp_args: ['-DGDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_14', '-DADW_VERSION_MIN_REQUIRED=ADW_VERSION_1_5', '-Wno-missing-field-initializers'],
  install: true,
  install_rpath: libdir_core,
  build_rpath: core_dir,
)
