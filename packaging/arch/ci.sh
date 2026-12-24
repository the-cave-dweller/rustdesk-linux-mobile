#!/bin/sh
# Run in a disposable archlinux:base-devel container with the sources at /src.
distro=arch
# shellcheck source=packaging/ci-lib.sh
. /src/packaging/ci-lib.sh

step "Arch build dependencies"
needed=$(cd "$src/packaging/arch" && bash -c '. ./PKGBUILD && echo "${depends[@]}" "${makedepends[@]}"')
pacman -Syu --noconfirm --needed base-devel patchelf
# Track new build dependencies separately so the installation tests start clean.
# shellcheck disable=SC2086
pacman -S --noconfirm --asdeps --needed git rust clang cmake nasm python \
    alsa-lib libxi libxkbcommon-x11 pam $needed

useradd -m "$user"
copy_tree
build_core

step "Build both Arch packages"
install -d -o "$user" "$home/build" "$home/packages"
as_user "cd packaging/arch && BUILDDIR=$home/build PKGDEST=$home/packages makepkg -f"
cp "$home"/packages/*.pkg.tar.zst "$out/"
list_packages
for file in "$out"/*.pkg.tar.zst; do
    pacman -Qip "$file"
    pacman -Qlpq "$file"
done

step "Remove the build dependencies"
while orphans=$(pacman -Qdttq); do
    # shellcheck disable=SC2086
    pacman -Rns --noconfirm $orphans
done
if pacman -Q gtk4 >/dev/null 2>&1 || pacman -Q qt6-base >/dev/null 2>&1; then
    echo "A toolkit is still installed before the installation test" >&2
    exit 1
fi

check_installed() {
    pacman -Qk "rustdesk-mobile-$1"
    pacman -Q libvpx aom libyuv opus openssl libvterm gst-plugin-pipewire
    core=/usr/lib/rustdesk-mobile/librustdesk.so
    test -s /usr/lib/systemd/system/rustdesk.service
    test -s /usr/share/applications/io.github.the_cave_dweller.RustDeskMobile.desktop
    test "$(patchelf --print-rpath /usr/bin/rustdesk)" = /usr/lib/rustdesk-mobile
    test "$(patchelf --print-soname "$core")" = librustdesk.so
    test -z "$(patchelf --print-rpath "$core")"
    patchelf --print-needed /usr/bin/rustdesk | grep -Fx librustdesk.so
    patchelf --print-needed /usr/bin/rustdesk | grep -F "$2"
    for libname in libvpx libaom libyuv libopus libssl libcrypto; do
        patchelf --print-needed "$core" | grep -E "^${libname}[.]so([.]|$)"
    done
    LD_BIND_NOW=1 check_program
}

step "Install the GTK package"
pacman -U --noconfirm "$out"/rustdesk-mobile-gtk-*.pkg.tar.zst
pacman -Q gtk4 libadwaita librsvg
check_installed gtk libadwaita-1.so

step "Replace GTK with Qt"
# The default answer to pacman's conflict prompt is no.
printf 'y\ny\n' | LC_ALL=C pacman -U "$out"/rustdesk-mobile-qt-*.pkg.tar.zst
if pacman -Q rustdesk-mobile-gtk >/dev/null 2>&1; then
    echo "The GTK package is still installed" >&2
    exit 1
fi
pacman -Q qt6-base qt6-declarative qt6-svg qt6-wayland
test -s /usr/lib/qt6/qml/QtQuick/Controls/qmldir
check_installed qt libQt6Quick.so
