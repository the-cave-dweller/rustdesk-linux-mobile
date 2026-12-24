#!/bin/sh
# Run as root in a clean Alpine 3.25 container with the checkout mounted at /src.
distro=alpine
. /src/packaging/ci-lib.sh

step "Alpine build dependencies"
cat /etc/alpine-release
case "$(apk --print-arch)" in
	aarch64|x86_64) ;;
	*) echo "Expected native aarch64 or x86_64"; exit 1 ;;
esac
apk add --no-cache binutils ca-certificates
# Read the recipe in a subshell so its build flags stay local.
deps=$(startdir="$src/packaging/alpine"; . "$startdir/APKBUILD"; printf '%s\n' "$makedepends")
# shellcheck disable=SC2086
apk add --no-cache --virtual .build alpine-sdk $deps
adduser -D "$user"
addgroup "$user" abuild
copy_tree

build_core
test -s "$tree/build-core/librustdesk.so"

step "Build both APKs and run the Meson tests"
as_user "abuild-keygen -a -n"
key=$(find "$home/.config/abuild" -type f -name '*.rsa.pub' -print)
test -f "$key"
cp "$key" /etc/apk/keys/
trap 'rm -f "/etc/apk/keys/${key##*/}"' EXIT
as_user "cd packaging/alpine && REPODEST=$home/packages abuild -d -K"
cp "$home"/packages/packaging/"$(apk --print-arch)"/rustdesk-mobile-*.apk "$out/"
list_packages

step "Drop development packages before the installation tests"
apk del --no-cache .build
if apk info -e qt6-qtbase || apk info -e gtk4.0; then
	echo "A build toolkit is still installed"
	exit 1
fi

verify_ui() {
	apk info -e "rustdesk-mobile-$1"
	test -x /usr/bin/rustdesk
	test -s /usr/lib/rustdesk-mobile/librustdesk.so
	test -s /usr/share/applications/io.github.the_cave_dweller.RustDeskMobile.desktop
	test ! -e /usr/lib/systemd/system/rustdesk.service
	readelf -d /usr/bin/rustdesk | grep -F '[/usr/lib/rustdesk-mobile]'
	readelf -lW /usr/bin/rustdesk | grep 'GNU_STACK.* 0x200000 '
	readelf -d /usr/bin/rustdesk | grep -F "$2"
	check_program
}

step "Install and test GTK"
apk add --no-cache "$out"/rustdesk-mobile-gtk-*.apk
verify_ui gtk libadwaita-1.so
if apk add --no-cache "$out"/rustdesk-mobile-qt-*.apk; then
	echo "The two frontends must conflict"
	exit 1
fi
apk del --no-cache rustdesk-mobile-gtk
step "Install and test Qt"
apk add --no-cache "$out"/rustdesk-mobile-qt-*.apk
if apk info -e rustdesk-mobile-gtk; then
	echo "The GTK frontend is still installed"
	exit 1
fi
verify_ui qt libQt6Quick.so
for module in Controls Controls/Material Dialogs Layouts; do
	test -s "/usr/lib/qt6/qml/QtQuick/$module/qmldir"
done
