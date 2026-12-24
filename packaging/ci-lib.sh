# Sourced by the packaging scripts in a disposable container.
set -eu
src=/src
user=builder
home=/home/$user
tree=$home/rustdesk-linux-mobile
out=$src/out/$distro

step() { printf '\n==== %s\n' "$*"; }
as_user() { su "$user" -s /bin/sh -c "cd '$tree' && $1"; }

copy_tree() {
    mkdir -p "$out" "$tree"
    for name in VERSION LICENSE README.md README.es.md meson.build meson_options.txt \
                backend data debian docs include packaging src tests tools; do
        cp -a "$src/$name" "$tree/"
    done
    chown -R "$user" "$tree"
}

build_core() {
    step "RustDesk core"
    as_user "env PATH='$home/.cargo/bin:$PATH' LTO=0 STATIC_VPX_PREFIX='${STATIC_VPX_PREFIX:-}' CARGO_BUILD_JOBS=3 CARGO_NET_RETRY=5 CARGO_PROFILE_RELEASE_OPT_LEVEL=2 bash backend/build.sh"
    lib=$tree/build-core/librustdesk.so
    test -s "$lib"
    if [ -n "$(patchelf --print-rpath "$lib")" ]; then
        patchelf --remove-rpath "$lib"
    fi
    test "$(patchelf --print-soname "$lib")" = librustdesk.so
    as_user "python3 tools/check_strings.py build-core/rustdesk"
    # Package only the shared library, never Cargo's intermediate files.
    rm -rf "$tree/build-core/rustdesk" "$home/.cargo/registry" "$home/.cargo/git"
}

list_packages() {
    step "Native packages"
    set -- "$out"/*
    test "$#" -eq 2 || { ls -la "$out"; echo "Expected GTK and Qt packages" >&2; exit 1; }
    for file do test -s "$file"; done
    ls -lh "$out"
}

check_program() {
    test -x /usr/bin/rustdesk
    expected=$(sed -n '2p' "$src/backend/UPSTREAM")
    actual=$(timeout 30 /usr/bin/rustdesk --version)
    printf 'RustDesk core %s\n' "$actual"
    test "$actual" = "$expected"
}
