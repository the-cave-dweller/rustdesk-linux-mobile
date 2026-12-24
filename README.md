<p align="center"><img src="data/icons/app.svg" width="88" alt=""></p>

# RustDesk Mobile for Linux

[Español](README.es.md) · [Packages](https://github.com/the-cave-dweller/rustdesk-linux-mobile/releases/latest) · [Test coverage](docs/STATUS.md)

Control a computer from a Linux phone using a touch interface, a virtual mouse or an on-screen joystick. Choose **GTK 4 and libadwaita** for Phosh and GNOME, or **Qt 6 Quick** for Plasma Mobile and Plasma. Both clients use the same RustDesk sessions, address books and settings.

This community fork builds the [RustDesk 1.5.5 core](https://github.com/rustdesk/rustdesk/tree/1.5.5) with a [native bridge](backend/README.md). The mobile project lives on `main`. The `master` branch retains the upstream checkout. RustDesk does not maintain or endorse the mobile clients.

## Get a package

Download **one** package from the [latest release](https://github.com/the-cave-dweller/rustdesk-linux-mobile/releases/latest). GTK and Qt provide the same `rustdesk` executable and can replace an existing desktop installation.

| System | ARM64 | x86-64 | Package |
| --- | --- | --- | --- |
| Debian 13 and compatible FuriOS versions | `arm64` | `amd64` | `.deb` |
| Alpine 3.25 and compatible postmarketOS versions | `aarch64` | `x86_64` | `.apk` |
| Fedora 45 | `aarch64` | `x86_64` | `.rpm` |
| Arch Linux | — | `x86_64` | `.pkg.tar.zst` |

For a FuriPhone running Phosh, choose the GTK `arm64.deb`. On Debian or FuriOS, download `install.sh` next to the package. Download `SHA256SUMS` and run `sha256sum --check --ignore-missing SHA256SUMS` in that directory. Check that each downloaded file passed before installing.

- Debian and FuriOS — `sh install.sh gtk` or `sh install.sh qt`
- Fedora — `sudo dnf install ./rustdesk-mobile-gtk-*.rpm`
- Arch — `sudo pacman -U ./rustdesk-mobile-gtk-*.pkg.tar.zst`
- Alpine and postmarketOS — see [APK signing and installation](packaging/alpine/README.md).

For Qt on Fedora or Arch, replace `gtk` with `qt`. [Development builds](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml) contain both variants in one archive.

## Connect

Enter the remote ID and wait for the computer to authorize the connection. If RustDesk loses contact with the ID server after a direct connection fails, choose **Connect via relay**. You can also append `/r` to the ID, for example `123456789/r`. Relay still needs a reachable ID server.

The client supports file transfers, terminal sessions, chat, shortcuts, private servers and address books. Video decoding can use GStreamer hardware codecs when available. Display capture and remote input depend on the permissions and portals exposed by the desktop.

## Build

To build both packages on Debian 13, install Rust 1.97 or a compatible newer toolchain with Cargo, then run these commands from the project root.

```sh
sudo apt install git ca-certificates devscripts equivs build-essential cmake clang libclang-dev nasm pkgconf libxml2-utils
sudo mk-build-deps --install --remove debian/control
STATIC_VPX_PREFIX=/usr backend/build.sh
dpkg-buildpackage -us -uc -b
```

For one frontend, after building the core, replace the last command with the following. Set `-Dui=qt` for Qt Quick.

```sh
meson setup build -Dui=gtk
meson compile -C build
meson test -C build --print-errorlogs
```

For isolated builds see the [packaging recipes](packaging/README.md). The code shared by both clients is in [src/core](src/core). The user interfaces are in [src/gtk](src/gtk) and [src/qt](src/qt).

## License

[AGPL-3.0-only](LICENSE). See [copyright notices](debian/copyright) and [icon credits](data/icons/README.md) for third-party material.
