#!/bin/sh
# Run as root in a fresh fedora:45 container with the source tree at /src.
distro=fedora
. /src/packaging/ci-lib.sh
spec=packaging/fedora/rustdesk-mobile.spec

step "Fedora build dependencies"
cat /etc/fedora-release
cd "$src"
# Install the SELinux transaction helpers before the policy package's scripts.
dnf -y -q --refresh --setopt=install_weak_deps=False install libselinux-utils policycoreutils
dnf -y -q upgrade
dnf -y -q install rpm-build systemd-rpm-macros util-linux shadow-utils findutils add-determinism linkdupes
for ui in gtk qt; do
    dnf -y -q builddep --define "ui $ui" "$spec"
done
rustc --version
cargo --version
pkg-config --modversion vpx aom libyuv opus

useradd -m "$user"
copy_tree
build_core

step "Build and test both Fedora packages"
for ui in gtk qt; do
    as_user "rpmbuild -bb --build-in-place --define 'ui $ui' $spec"
done
cp "$home"/rpmbuild/RPMS/*/*.rpm "$out/"
list_packages
for file in "$out"/*.rpm; do
    rpm -qlp "$file"
    rpm -qp --conflicts "$file" | grep -Fx rustdesk
    rpm -qp --requires "$file"
    if rpm -qp --provides "$file" | grep -F librustdesk.so; then
        echo "The private library is exposed to other packages" >&2
        exit 1
    fi
done

step "Remove development packages before installation"
dnf -y -q remove '*-devel' >/dev/null
if rpm -q gtk4 >/dev/null || rpm -q qt6-qtbase >/dev/null; then
    echo "A build toolkit is still installed" >&2
    exit 1
fi

check_installed() {
    rpm -V "rustdesk-mobile-$1"
    rpm -q libvpx libaom libyuv opus pipewire-gstreamer
    test -s /usr/lib/systemd/system/rustdesk.service
    ldd /usr/bin/rustdesk | grep -F 'librustdesk.so => /usr/lib64/rustdesk-mobile/librustdesk.so'
    check_program
}

step "Install and test GTK"
dnf -y install "$out"/rustdesk-mobile-gtk-*.rpm
rpm -q gtk4 libadwaita librsvg2
check_installed gtk

step "Replace GTK with Qt and test Qt"
dnf -y install --allowerasing "$out"/rustdesk-mobile-qt-*.rpm
if rpm -q rustdesk-mobile-gtk >/dev/null; then
    echo "The GTK package is still installed" >&2
    exit 1
fi
rpm -q qt6-qtbase-gui qt6-qtdeclarative qt6-qtsvg
test -s /usr/lib64/qt6/qml/QtQuick/Controls/qmldir
check_installed qt
