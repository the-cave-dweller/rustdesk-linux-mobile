# Distribution builds

Run the following commands at the repository root, using an ARM64 or x86-64 Docker host for the target architecture. Arch uses x86-64 only. A fresh container installs the build tools, compiles the pinned RustDesk core once, builds both frontends and tests the packages. The packaging scripts modify the container's package database. Run them only in a disposable container.

```sh
distro=debian
case "$distro" in
  debian) image=debian:trixie ;;
  alpine) image=alpine:3.25 ;;
  fedora) image=fedora:45 ;;
  arch) image=archlinux:base-devel ;;
  *) exit 1 ;;
esac
mkdir -p "out/$distro"
docker run --rm --mount "type=bind,src=$PWD,dst=/src,readonly" \
  --mount "type=bind,src=$PWD/out/$distro,dst=/src/out/$distro" \
  --workdir /src "$image" sh "packaging/$distro/ci.sh"
```

Change `distro` before running the block. Use a fresh output directory for each run. See [Debian](debian/ci.sh), [Alpine](alpine/README.md), [Fedora](fedora/rustdesk-mobile.spec) and [Arch](arch/PKGBUILD).

The [workflow](../.github/workflows/build.yml) runs on pushes and pull requests to `main` and on manual dispatch. It publishes a release only for a pushed tag matching `mobile-v*` after all seven jobs pass. Each archive contains the GTK and Qt variants. Alpine release files have an architecture suffix to distinguish the two builds.
