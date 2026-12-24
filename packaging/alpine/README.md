# Alpine Linux 3.25

Build on the target architecture, either `aarch64` or `x86_64`, with the
`main` and `community` repositories enabled. Install `alpine-sdk` and run
these commands as a member of the `abuild` group from the root of the
checkout or extracted source archive.

```sh
abuild-keygen -a -i  # only if you have no signing key yet
cd packaging/alpine
REPODEST="$HOME/packages" abuild -r
```

Both frontends use the same RustDesk core. If `build-core/librustdesk.so`
is missing, the recipe runs `backend/build.sh` and needs network access for
the pinned upstream sources and their dependencies. Start with a clean
source tree when updating the core or switching architectures.

Choose one package in `~/packages/packaging/ARCH/`. As root, install
`rustdesk-mobile-gtk` for Phosh and GNOME or `rustdesk-mobile-qt` for Plasma
Mobile and other Qt desktops.

```sh
apk add ./rustdesk-mobile-gtk-*.apk
# To switch to Qt later
apk del rustdesk-mobile-gtk
apk add ./rustdesk-mobile-qt-*.apk
```

CI uses a temporary signing key. Verify the artifact's origin and checksum
before adding `--allow-untrusted` to an install command for a CI build.

Launch RustDesk from your desktop session. The packages omit the systemd
unit on Alpine and do not start an OpenRC service. Wayland screen sharing
requires PipeWire and a working desktop portal for your session. For X11
keyboard and mouse control, install `xdotool` to provide `libxdo`.
