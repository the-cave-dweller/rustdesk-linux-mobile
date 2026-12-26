#!/bin/bash
# Builds the official core of RustDesk for Linux as a library, without Flutter:
# build-core/librustdesk.so, with the C interface of include/rustdesk_core.h.
#
#   backend/build.sh [folder of the sources of RustDesk]
#
# The sources are downloaded the first time, at the version in backend/UPSTREAM,
# and the patches of backend/patches are applied to them.
#
#   TARGET=aarch64-unknown-linux-gnu   builds for another architecture, with the
#                                      libraries of Debian for it (arm64)
#   SYSROOT=/folder                    where those are, when it is not the system
#   LTO=0                              much faster, for a larger library
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
{ read -r url; read -r tag; read -r commit; } < "$root/backend/UPSTREAM"
source=${1:-$root/build-core/rustdesk}
out=$root/build-core
host=$(rustc -vV | sed -n 's/^host: //p')
target=${TARGET:-$host}
mkdir -p "$out"

if [ ! -e "$source/.git" ]; then
    git clone --depth 1 --branch "$tag" --recurse-submodules --shallow-submodules "$url" "$source"
fi
source=$(cd "$source" && pwd)
if [ "$(git -C "$source" rev-parse HEAD)" != "$commit" ]; then
    echo "$source is not RustDesk $tag ($commit)" >&2
    exit 1
fi
if [ ! -f "$source/libs/hbb_common/Cargo.toml" ]; then
    git -C "$source" submodule update --init --recursive --depth 1
fi
if [ ! -d "$source/libs/frb" ]; then
    for patch in "$root"/backend/patches/*.patch; do
        git -C "$source" apply --whitespace=nowarn "$patch"
    done
else
    # Existing mobile checkout. Reject local conflicts before mixing frame ABIs.
    if [ ! -f "$source/src/mobile_frame.rs" ]; then
        git -C "$source" apply --whitespace=nowarn "$root/backend/patches/0005-mobile-video-and-frame-ownership.patch"
    fi
    if ! grep -q 'fn rd_video_target(' "$source/src/flutter.rs"; then
        git -C "$source" apply --whitespace=nowarn "$root/backend/patches/0006-adaptive-video.patch"
    fi
fi
# The place that the code generator of Flutter fills upstream.
mkdir -p "$source/libs/frb"
cp -r "$root/backend/frb/." "$source/libs/frb/"
python3 "$root/backend/bridge/gen_bridge.py" "$source/src/flutter_ffi.rs" "$out/bridge_generated.rs" "$out/functions.txt"
cmp -s "$out/bridge_generated.rs" "$source/src/bridge_generated.rs" || cp "$out/bridge_generated.rs" "$source/src/bridge_generated.rs"

# Build native packages against the libraries shipped by the distribution.
# Some libyuv packages ship headers and libyuv.so without a pkg-config file.
sysroot=${SYSROOT:-}
multiarch=$(echo "$target" | sed 's/-unknown-/-/; s/^armv7/arm/')
if [ "$target" = "$host" ]; then
    export OPENSSL_NO_VENDOR=1
    if ! pkg-config --exists libyuv; then
        mkdir -p "$out/pkgconfig"
        cat > "$out/pkgconfig/libyuv.pc" <<'EOF'
Name: libyuv
Description: Pixel format conversion and scaling
Version: 0
Libs: -lyuv
Cflags: -I/usr/include
EOF
        export PKG_CONFIG_PATH="$out/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    fi
    pkg-config --print-errors --exists libyuv vpx aom opus
    # A phone can have a newer libvpx soname than the Debian build host.
    # Reuse scrap's static library path for VPX only, keeping other codecs dynamic.
    if [[ -n ${STATIC_VPX_PREFIX:-} ]]; then
        case "$target" in
            aarch64-*) triplet=arm64-linux ;;
            x86_64-*) triplet=x64-linux ;;
            *) echo "Unsupported static VPX target: $target" >&2; exit 1 ;;
        esac
        archive="$STATIC_VPX_PREFIX/lib/$multiarch/libvpx.a"
        test -s "$archive" || { echo "Missing $archive" >&2; exit 1; }
        export VCPKG_ROOT="$out/vpx" NO_PKG_CONFIG_libvpx=1
        dir="$VCPKG_ROOT/installed/$triplet"
        mkdir -p "$dir/lib"
        ln -sfn "$archive" "$dir/lib/libvpx.a"
        ln -sfn "$STATIC_VPX_PREFIX/include" "$dir/include"
    fi
else
    # Debian cross builds use the headers and libraries of the target sysroot.
    lower=$(echo "$target" | tr - _)
    upper=$(echo "$lower" | tr a-z A-Z)
    export "CARGO_TARGET_${upper}_LINKER=$multiarch-gcc"
    export "CC_$lower=$multiarch-gcc" "CXX_$lower=$multiarch-g++" "AR_$lower=$multiarch-ar"
    mkdir -p "$out/$multiarch/pkgconfig"
    printf '%s\n' 'Name: libyuv' 'Description: Pixel format conversion' 'Version: 0' 'Libs: -lyuv' 'Cflags: -I/usr/include' > "$out/$multiarch/pkgconfig/libyuv.pc"
    export PKG_CONFIG_ALLOW_CROSS=1 "PKG_CONFIG_LIBDIR_$lower=$sysroot/usr/lib/$multiarch/pkgconfig:$sysroot/usr/share/pkgconfig:$out/$multiarch/pkgconfig"
    export BINDGEN_EXTRA_CLANG_ARGS="--target=$multiarch -I$sysroot/usr/include/$multiarch"
    if [ -n "$sysroot" ]; then
        export "PKG_CONFIG_SYSROOT_DIR_$lower=$sysroot"
        export "CFLAGS_$lower=--sysroot=$sysroot" "CXXFLAGS_$lower=--sysroot=$sysroot" "CARGO_TARGET_${upper}_RUSTFLAGS=-C link-arg=--sysroot=$sysroot"
        BINDGEN_EXTRA_CLANG_ARGS+=" --sysroot=$sysroot"
    fi
fi
if [ "${LTO:-1}" = 0 ]; then
    export CARGO_PROFILE_RELEASE_LTO=false CARGO_PROFILE_RELEASE_CODEGEN_UNITS=16
fi
# libwebm uses uint32_t without including its declaration on recent GCC.
export CXXFLAGS="${CXXFLAGS:-} -include stdint.h"
export CARGO_PROFILE_RELEASE_STRIP=symbols CARGO_PROFILE_RELEASE_RPATH=false

cd "$source"
# Use a stable source prefix in Rust diagnostics and release binaries.
if [ "$target" = "$host" ]; then
    # Parse ordinary flags before joining them with Cargo's unit separator.
    # An empty first argument is a second input file to rustc.
    if [[ -n ${CARGO_ENCODED_RUSTFLAGS:-} ]]; then
        IFS=$'\x1f' read -r -a flags <<< "$CARGO_ENCODED_RUSTFLAGS"
    else
        read -r -a flags <<< "${RUSTFLAGS:-}"
    fi
    case "$target" in *-musl*) flags+=(-C target-feature=-crt-static) ;; esac
    cargo_home=${CARGO_HOME:-$HOME/.cargo}
    # C dependencies may embed absolute source names through __FILE__.
    if [[ "$source$cargo_home" != *[[:space:]]* ]]; then
        prefixes="-ffile-prefix-map=$source=/usr/src/rustdesk -ffile-prefix-map=$cargo_home=/usr/src/cargo"
        export CFLAGS="${CFLAGS:-} $prefixes" CXXFLAGS="$CXXFLAGS $prefixes"
    fi
    flags+=("--remap-path-prefix=$source=/usr/src/rustdesk" "--remap-path-prefix=$cargo_home=/usr/src/cargo")
    CARGO_ENCODED_RUSTFLAGS=$(IFS=$'\x1f'; printf '%s' "${flags[*]}")
    export CARGO_ENCODED_RUSTFLAGS
fi
cargo rustc --locked --release --lib --crate-type cdylib --features flutter,gstcodec,linux-pkg-config --target "$target" -- \
    -C link-arg=-Wl,-soname,librustdesk.so
[ "$target" = "$host" ] || out=$out/$multiarch
mkdir -p "$out"
install -m 644 "target/$target/release/liblibrustdesk.so" "$out/librustdesk.so"
ls -l "$out/librustdesk.so"
