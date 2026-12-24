# Test coverage

The test suite uses Meson. The gesture tests cover touch input, including multi-finger gestures. The relay tests exercise the session's event handler with a simulated bridge, including the three dialog actions, password errors, a forced relay and an already established connection.

## Mobile 0.2.1

A GTK ARM64 package using the original mobile 0.2.0 shared library based on RustDesk 1.5.5 was installed on a FuriPhone running FuriOS. An outgoing relay connection over Wayland reached the authentication prompt. Testing stopped there. An isolated GTK run at 410×780 reproduced the connection error and verified the relay button.

The distribution recipes rebuild the library from source. The FuriPhone result does not cover these new binaries. The build jobs check packaging and startup without opening remote sessions.

## Native package checks

On Arch Linux x86-64 both frontends linked to the rebuilt RustDesk 1.5.5 library and reported the expected version. Both Meson test suites passed. On Alpine x86-64 the musl build was checked for command-line argument handling. The [package workflow](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml) tracks the outcome for each distribution and architecture.

## Previous desktop tests

The 0.2.0 development build was tested on Ubuntu 24.04 under X11 with a 360×740 window. The two interfaces connected by direct IP. Tests covered VP9 display, pointer and keyboard input, file transfers, terminal tabs and chat.

## Remaining device tests

Check remote video, gestures, hardware decoding, mobile keyboards, private servers and screen sharing on physical devices. Qt on a phone, camera access and remote control through Wayland portals need separate validation.
