icons = run_command('sh', '-c', 'ls "$1"/icons/rd-*.svg', 'sh', meson.current_source_dir(), check: true).stdout().strip().split('\n')
if get_option('ui') == 'gtk'
  # The list of icons is the folder.
  lines = []
  foreach i : icons
    lines += '    <file alias="scalable/actions/' + i.split('/')[-1] + '" preprocess="xml-stripblanks">data/icons/' + i.split('/')[-1] + '</file>'
  endforeach
  xml = configure_file(input: 'resources.gresource.xml.in', output: 'resources.gresource.xml', configuration: {'ICONS': '\n'.join(lines)})
  gtk_resources = import('gnome').compile_resources('resources', xml,
    source_dir: [meson.project_source_root()], c_name: 'rustdesk_mobile')
endif

install_data('icons/app.svg', rename: app_id + '.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
conf = {'APP_ID': app_id, 'BINARY': program, 'VERSION': meson.project_version(), 'TOOLKIT': get_option('ui') == 'qt' ? 'Qt' : 'GTK'}
configure_file(input: 'app.desktop.in', output: app_id + '.desktop', configuration: conf, install_dir: get_option('datadir') / 'applications')
configure_file(input: 'app.metainfo.xml.in', output: app_id + '.metainfo.xml', configuration: conf, install_dir: get_option('datadir') / 'metainfo')
configure_file(input: 'rustdesk.service.in', output: 'rustdesk.service', configuration: {'PROGRAM': get_option('prefix') / get_option('bindir') / program},
  install_dir: get_option('prefix') / 'lib/systemd/system')
