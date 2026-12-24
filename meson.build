project('rustdesk-mobile', ['c', 'cpp'],
  version: run_command('cat', files('VERSION'), check: true).stdout().strip(),
  license: 'AGPL-3.0-only',
  meson_version: '>= 1.0.0',
  default_options: ['cpp_std=c++17', 'buildtype=release', 'warning_level=2', 'b_ndebug=if-release'],
)

app_id = 'io.github.the_cave_dweller.RustDeskMobile'
# RustDesk starts itself again by the path of its program, and its service and
# its links look for it under this name.
program = 'rustdesk'
libdir_core = get_option('prefix') / get_option('libdir') / 'rustdesk-mobile'

core_dir = get_option('core') != '' ? get_option('core') : meson.project_source_root() / 'build-core'
rustdesk_dep = meson.get_compiler('cpp').find_library('rustdesk', dirs: core_dir)
install_data(core_dir / 'librustdesk.so', install_dir: libdir_core, install_mode: 'rw-r--r--')

subdir('src/core')
subdir('data')
if get_option('ui') == 'gtk'
  subdir('src/gtk')
else
  subdir('src/qt')
endif
subdir('tests')
