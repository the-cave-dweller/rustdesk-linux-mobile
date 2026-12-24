#!/bin/sh
# Debian 13 native build, arm64 or amd64.
distro=debian
. /src/packaging/ci-lib.sh
export DEBIAN_FRONTEND=noninteractive
step "Debian build tools"
apt-get update
apt-get install -y --no-install-recommends git ca-certificates curl devscripts equivs \
    build-essential cmake clang libclang-dev nasm pkgconf python3 python3-apt patchelf \
    libxml2-utils xz-utils
useradd -m "$user"
copy_tree
as_user "sh packaging/debian/sync-version.sh"
cd "$home"
mk-build-deps --install --remove --tool 'apt-get -y --no-install-recommends' "$tree/debian/control"
curl --proto '=https' -fsSL https://sh.rustup.rs -o /tmp/rustup-init.sh
as_user "sh /tmp/rustup-init.sh -y --profile minimal --default-toolchain 1.97.0 --no-modify-path"
export PATH=$home/.cargo/bin:$PATH
export STATIC_VPX_PREFIX=/usr
build_core
if patchelf --print-needed "$tree/build-core/librustdesk.so" | grep -q '^libvpx[.]so'; then
    echo "Unexpected runtime dependency on the build host's libvpx" >&2
    exit 1
fi
step "Build Debian packages and run Meson tests"
as_user "DEB_BUILD_OPTIONS='parallel=3' dpkg-buildpackage -us -uc -b"
cp "$home"/rustdesk-mobile-gtk_*.deb "$home"/rustdesk-mobile-qt_*.deb "$out/"
list_packages
for file in "$out"/*.deb; do
    test "$(dpkg-deb -f "$file" Version)" = "$(cat "$tree/VERSION")"
done
python3 "$tree/tools/check_deb.py" "$out"/*.deb
for ui in gtk qt; do
    step "Install $ui"
    apt-get install -y --no-install-recommends "$out"/rustdesk-mobile-"$ui"_*.deb
    dpkg-query -W -f='${Status}\n' "rustdesk-mobile-$ui" | grep -Fx 'install ok installed'
    check_program
done
if dpkg-query -W -f='${Status}\n' rustdesk-mobile-gtk 2>/dev/null | grep -Fxq 'install ok installed'; then
    echo "The two UI packages must replace each other" >&2
    exit 1
fi
cp "$tree/tools/install.sh" "$tree/tools/install-over-ssh.sh" "$out/"
