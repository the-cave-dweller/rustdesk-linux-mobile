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

## Moving to a new version of RustDesk

1. Put its tag and its commit in `UPSTREAM`.
2. Apply the patches to its sources, fix what no longer applies, and write them again with `git diff`.
3. `backend/build.sh`. Functions whose types the generator does not know are reported by the compiler.
4. `tools/check_strings.py build-core/rustdesk`.
