# The core

`librustdesk.so` is the official core of RustDesk for Linux: the one of its desktop program, with its service, its
server, its codecs and its protocol. It is built from the sources of the version in `UPSTREAM`, without Flutter.

```sh
backend/build.sh          # leaves build-core/librustdesk.so
```

It needs Rust 1.97, clang, nasm, cmake and the libraries of `debian/control`. The first time it downloads the sources
and the libraries of Rust. `LTO=0` makes it much faster to build and larger. Native builds link to libvpx, AOM, Opus, libyuv and OpenSSL from the distribution. Debian packages use `STATIC_VPX_PREFIX=/usr` to include the distribution’s libvpx archive. This also lets them run on systems with a newer libvpx ABI. Rebuild the Debian packages after libvpx updates. The third patch updates the locked OpenSSL bindings for systems with OpenSSL 4. The fourth patch preserves command-line arguments on musl when a native launcher loads the library. Use an empty build-core directory after changing the patch series.

## How the interface reaches it

Upstream, the interface is written in Dart and calls the public functions of `src/flutter_ffi.rs` through generated code.
Here that generated file is another one:

- `bridge/gen_bridge.py` reads `flutter_ffi.rs` and writes `src/bridge_generated.rs`: every public function can be called
  by its name with its arguments in JSON. The template is `bridge/bridge.rs`, and `include/rustdesk_core.h` is what C sees.
- `frb/` stands in for the crate `flutter_rust_bridge`: only the two types that upstream uses of it.
- `patches/` has what else changes: no tray icon, no GTK 3 (it cannot live in one process with GTK 4), `pkexec` in place
  of the password window made with GTK 3, a connection manager that may be the main window, as on Android, and deploying
  from the program. The second patch adds the feature `gstcodec`: H264 and H265 decoded by the hardware through
  GStreamer. It takes the decoder of the system that says to be of the hardware (`droidvdec` on phones that run on the
  drivers of Android, V4L2, VA-API) after trying it with a small picture, and only then tells the other side that it
  can. `RUSTDESK_GST_DECODER` names another one, such as `avdec_h264`, to try it on a computer.

So the interface gets the same events and calls the same functions as the Android app.

## Video in 0.2.3

Rebuild both components. Patch 0006 extends the frame ABI and the session
target. The GTK frontend detects the ARM64 GstDroid libraries, respects
an existing `GSK_RENDERER` and otherwise selects GL for that process. It
requests native frames only after creating a shared GLES 3 context, checking
the EGL extensions and linking the external texture shader. Qt continues to
receive full-size RGBA.

For `droidvdec`, `droideglsink` proposes the Android buffer pool required for
`memory:DroidMediaQueueBuffer`. A normal appsink cannot substitute for this
negotiation. The decoder and GTK each keep at most one pending picture. A
GstBuffer reference protects the Gralloc allocation through import with
`EGL_NATIVE_BUFFER_ANDROID`. GLES samples it as an external texture and
renders an ordinary GL texture for GSK. The source planes remain unmapped.
One GPU pass, a completion wait and composition are still necessary. No
readback is used in normal rendering. The compositor does not need a Linux
DMA-BUF Wayland protocol.

An EGL failure requests a fresh picture and retries using memory output.
Set `RUSTDESK_DROID_EGL=0` at launch to disable the native path and the GL
renderer preference. VP9 is probed with a grey profile 0 keyframe. Unsupported
profiles and failed VP9 acceleration use libvpx. Manual codec choices take
precedence over automatic VP9 selection.

For a single GTK view, picture size and zoom determine whether the texture
can be halved or quartered along each axis. The software path scales I420
before converting to RGBA using libyuv's platform dispatch. The source
dimensions still drive recording, cursor input and orientation validation.

The existing FPS controller applies temporary upper bounds, subject to any
lower user limit. Five quiet samples at 0–2 FPS cap the rate at 12 until
activity reaches 5 FPS. Hidden views use 5, and the FLX1s panel reporting
DPMS off uses 2. Battery temperature at 42 °C caps it at 15 until below
39 °C. Discharging at 15% or lower caps it at 20 until above 20% or charging.
Power readings are optional. Recordings bypass these additional caps.
The thresholds are initial tuning choices and do not change system settings.

## Video in 0.2.2

Rebuild the core and frontend together. Patch 0005 adds the native frame functions.
The UI claims the pixel storage once with `rd_frame_take` and releases its token
when the final GBytes reference disappears. Each display recycles at most two
idle buffers. GTK creates its texture at paint time. This avoids the full-frame
copy in the UI. The conversion to RGB and the graphics driver's texture upload
can still consume CPU and memory bandwidth.

GStreamer gets two seconds to produce the first picture. A pending read leaves
the failure counter unchanged. A real error or a persistent stall triggers
codec renegotiation. The receiver checks for delayed output on a static screen,
then goes back to a blocking wait. When every GTK view is hidden, the adaptive
controller temporarily caps the requested rate at 5 FPS unless recording.
The setting is local to that connection. The remote resolution is unchanged.

To test on a native Linux build host, run the following in the patched RustDesk
core after running the bridge generator. Use the same pkg-config environment
as the build. The decoder tests use GStreamer with the libav, x264 and x265
plugins. Check for skipped tests if a codec plugin is unavailable.

```sh
cargo test --locked -p scrap --features gstcodec,linux-pkg-config --lib gstcodec -- --nocapture
cargo test --locked -p rustdesk --features flutter,gstcodec,linux-pkg-config --lib -- mobile_ manual_fps_update --nocapture --test-threads=1
```

## Moving to a new version of RustDesk

1. Put its tag and its commit in `UPSTREAM`.
2. Apply the patches to its sources, fix what no longer applies, and write them again with `git diff`.
3. `backend/build.sh`. Functions whose types the generator does not know are reported by the compiler.
4. `tools/check_strings.py build-core/rustdesk`.
