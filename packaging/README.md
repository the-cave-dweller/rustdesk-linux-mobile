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

## Publishing a release

Increase the number in `VERSION` (for example, from `0.2.1` to `0.2.2`) and push the change to `main`. The [workflow](../.github/workflows/build.yml) compares the version before and after the push. After all seven builds and their installation tests succeed, it creates `mobile-vX.Y.Z` at the tested commit and publishes the 14 packages, two Debian installers and `SHA256SUMS`. Alpine filenames include the architecture.

The Debian build adds a changelog entry in its temporary copy if needed. To supply your own release notes for Debian, update `debian/changelog` to match `VERSION` in the same commit.

Pushes with the same version, pull requests and manual workflow runs produce build artifacts only. A failed build can be rerun from Actions. To request a release explicitly, push a `mobile-vX.Y.Z` tag matching `VERSION` at the desired commit. The workflow leaves existing releases under either `vX.Y.Z` or `mobile-vX.Y.Z` intact.
