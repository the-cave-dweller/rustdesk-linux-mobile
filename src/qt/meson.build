qt6 = import('qt6')
qt_dep = dependency('qt6', version: '>= 6.4', modules: ['Core', 'Gui', 'Qml', 'Quick', 'QuickControls2', 'Svg'])

# The QML files and the icons are the ones in their folders.
qml = run_command('sh', '-c', 'cd "$1" && ls *.qml', 'sh', meson.current_source_dir() / 'qml', check: true).stdout().strip().split('\n')
lines = []
foreach f : qml
  lines += '    <file alias="qml/' + f + '">' + meson.current_source_dir() / 'qml' / f + '</file>'
endforeach
foreach i : icons
  lines += '    <file alias="icons/' + i.split('/')[-1] + '">' + i + '</file>'
endforeach
qrc = configure_file(input: 'files.qrc.in', output: 'files.qrc', configuration: {'FILES': '\n'.join(lines)})

executable(program,
  'main.cpp', 'Bridge.cpp', 'CameraView.cpp', 'Icons.cpp', 'RemoteScreen.cpp', 'SessionBridge.cpp', 'TerminalView.cpp', 'Typing.cpp', 'Values.cpp',
  qt6.compile_moc(headers: files('Bridge.h', 'CameraView.h', 'RemoteScreen.h', 'SessionBridge.h', 'TerminalView.h'), dependencies: [qt_dep, core_dep]),
  qt6.compile_resources(sources: qrc),
  dependencies: [core_dep, qt_dep, dependency('libqrencode')],
  cpp_args: ['-DQT_NO_KEYWORDS', '-Wno-missing-field-initializers'],
  install: true,
  install_rpath: libdir_core,
  build_rpath: core_dir,
)
