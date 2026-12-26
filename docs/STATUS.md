# Test coverage

The test suite uses Meson. The gesture tests cover touch input, including multi-finger gestures. The relay tests exercise the session's event handler with a simulated bridge, including the three dialog actions, password errors, a forced relay and an already established connection.

## Mobile 0.2.3

On 26 December 2026 a temporary diagnostic on a FuriPhone FLX1s running
FuriOS exercised the patched Rust GStreamer decoder and GTK DroidVideo
renderer in an unmapped window. It used native Mali-G68 MC4 GLES 3.2.
No client package was installed and no remote desktop was opened.

The separate RGBA Gralloc control checked two DMA-BUF handles and red and
green pixels. For 3840 × 2160 H.264 and VP9, the native decoder instead
negotiated YV12 on a DroidMediaQueueBuffer. A borrowed /dmabuf:Gralloc
descriptor was observed in both handles. Rendering used the native handle,
without assuming a linear plane layout. The single-input test produced a
picture for each codec. Both hardware capability probes passed.

Three short runs repeated a synthetic 4K keyframe with four color quadrants,
40 ms input spacing and alternating route order. Each route delivered 11
pictures per run. The table reports process CPU milliseconds per picture
over the final eight intervals, excluding startup and the color readback.
The smaller output is 960 × 540 for a 720 pixel target.

| Video path | Run 1 | Run 2 | Run 3 | Median |
| --- | ---: | ---: | ---: | ---: |
| H.264, full I420 to RGBA | 40.595 | 14.849 | 38.676 | 38.676 |
| H.264, scale I420 then convert | 10.502 | 15.167 | 10.257 | 10.502 |
| H.264, Gralloc and GLES | 2.931 | 2.858 | 2.891 | 2.891 |
| VP9, Gralloc and GLES | 2.847 | 2.861 | 2.853 | 2.853 |

The memory routes ended at the RGBA vector. The GLES path included texture
creation, GPU completion and release. These results exclude networking,
the session UI, actual display presentation, GPU energy and other processes.
They cannot predict total CPU or battery savings. Feeding keyframes without
pacing yielded incomplete memory runs, so those are excluded. FuriOS logged
a missing optional libI420colorconvert.so during the memory tests. All
paced tests delivered their expected count. Output quadrant positions were
correct. In the tagged H.264 pattern, the largest sampled difference from an
FFmpeg RGB reference was 11 out of 255 in one channel. Do not assume exact
color equivalence between driver conversions.

Host tests covered VP9 resizing, delayed H.264, stall recovery, power limits,
frame ownership, visibility and manual FPS. Native GTK and Qt builds and the
ARM64 GTK build under QEMU passed touch, relay and frame ownership tests.
The ARM64 package still needs a full connection test. Repeat with identical
content, codec, resolution and rate, with and without the native path.
Verify zoom, rotation, minimize and restore, recording and color on actual
desktop content. Compare CPU over equal windows and check for thermal drift.

## Mobile 0.2.2

On x86-64, the GStreamer tests decoded H.264 and H.265 with libav. A synthetic
3840 × 2160 H.264 picture arrived after an injected 125 ms delay with no second
input. A sink dropping all output timed out in two seconds. A loopback test
checked the temporary 24 → 5 → 24 FPS transition, including recording and a
second visible view. The GTK widget displayed the latest 4K frame on each of
three hide and restore cycles under Xvfb.

The GTK ARM64 build passed the touch, relay and frame ownership tests under
QEMU. The last test checks pointer identity, delayed release, display switches,
truncated buffers and a stale picture with the same byte count after rotation.

The MediaTek decoder and actual CPU savings on FuriOS remain unverified.
For a device comparison, use the same screen content, resolution and FPS as
the baseline. Check for the first GStreamer picture in the log and the negotiated
codec on the host. Compare equal sampling windows with the session visible,
hidden and restored. Include reconnect, rotation and a static desktop.

## Mobile 0.2.1

A GTK ARM64 package using the original mobile 0.2.0 shared library based on RustDesk 1.5.5 was installed on a FuriPhone running FuriOS. An outgoing relay connection over Wayland reached the authentication prompt. Testing stopped there. An isolated GTK run at 410×780 reproduced the connection error and verified the relay button.

The distribution recipes rebuild the library from source. The FuriPhone result does not cover these new binaries. The build jobs check packaging and startup without opening remote sessions.

## Native package checks

On Arch Linux x86-64 both frontends linked to the rebuilt RustDesk 1.5.5 library and reported the expected version. Both Meson test suites passed. On Alpine x86-64 the musl build was checked for command-line argument handling. The [package workflow](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml) tracks the outcome for each distribution and architecture.

## Previous desktop tests

The 0.2.0 development build was tested on Ubuntu 24.04 under X11 with a 360×740 window. The two interfaces connected by direct IP. Tests covered VP9 display, pointer and keyboard input, file transfers, terminal tabs and chat.

## Remaining device tests

Check remote video, gestures, hardware decoding, mobile keyboards, private servers and screen sharing on physical devices. Qt on a phone, camera access and remote control through Wayland portals need separate validation.
