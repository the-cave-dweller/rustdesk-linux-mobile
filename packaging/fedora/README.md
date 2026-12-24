# Fedora 45

Build on the target architecture, either aarch64 or x86_64. Run these
commands from the top of a checkout or an unpacked source archive.

```sh
sudo dnf install libselinux-utils policycoreutils rpm-build systemd-rpm-macros
spec=packaging/fedora/rustdesk-mobile.spec
for ui in gtk qt; do
    sudo dnf builddep --define "ui $ui" "$spec"
done
bash backend/build.sh
patchelf --remove-rpath build-core/librustdesk.so
for ui in gtk qt; do
    rpmbuild -bb --build-in-place --define "ui $ui" "$spec"
done
```

The first build downloads the pinned RustDesk sources and Cargo dependencies.
Both packages use the same core, linked to Fedora's VPX, AV1, YUV and Opus
libraries. Each build runs the Meson tests and checks the library paths.

Choose one RPM from `~/rpmbuild/RPMS/`. The GTK interface suits Phosh and
GNOME. The Qt interface suits Plasma Mobile and Plasma.

```sh
sudo dnf install ~/rpmbuild/RPMS/*/rustdesk-mobile-gtk-*.rpm
# To switch to Qt, review the proposed removals before confirming.
sudo dnf install --allowerasing ~/rpmbuild/RPMS/*/rustdesk-mobile-qt-*.rpm
```

Both interfaces and the desktop RustDesk package own `/usr/bin/rustdesk`
and `rustdesk.service`. They cannot be installed together.

Run the complete package and installation tests from the source directory
in a disposable container.

```sh
podman run --rm -v "$PWD:/src:Z" -w /src fedora:45 sh packaging/fedora/ci.sh
```

The two RPMs are copied to `out/fedora/`.
