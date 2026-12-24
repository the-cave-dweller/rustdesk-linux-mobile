test('touch', executable('touch_test', 'touch_test.cpp', '../src/core/Canvas.cpp', '../src/core/Gestures.cpp', '../src/core/Timer.cpp',
  include_directories: core_inc, dependencies: dependency('glib-2.0')))

# The bridge functions are supplied by the test, with no calls to the Rust library.
test('relay', executable('relay_test', 'relay_test.cpp',
  link_with: core_lib, include_directories: core_inc, dependencies: core_deps, cpp_args: core_args))
