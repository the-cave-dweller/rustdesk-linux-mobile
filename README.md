<p align="center"><img src="data/icons/app.svg" width="88" alt=""></p>

# RustDesk Mobile for Linux

[Español](README.es.md) · [Packages](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml) · [Test coverage](docs/STATUS.md)

Control a computer from a Linux phone using a touch interface, a virtual mouse or an on-screen joystick. Choose **GTK 4 and libadwaita** for Phosh and GNOME, or **Qt 6 Quick** for Plasma Mobile and Plasma. Both clients use the same RustDesk sessions, address books and settings.

This community fork builds the [RustDesk 1.5.5 core](https://github.com/rustdesk/rustdesk/tree/1.5.5) with a [native bridge](backend/README.md). The mobile project lives on `main`. The `master` branch retains the upstream checkout. RustDesk does not maintain or endorse the mobile clients.

## Get a package

Open [Linux mobile packages](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml), select a successful run, then download the artifact for your system. Each archive contains GTK and Qt packages. Install **one** of them. They provide the same `rustdesk` executable and can replace an existing desktop installation.

| System | ARM64 artifact | x86-64 artifact | Package |
| --- | --- | --- | --- |
| Debian 13 and compatible FuriOS versions | `rustdesk-mobile-debian-arm64` | `rustdesk-mobile-debian-amd64` | `.deb` |
| Alpine 3.25 and compatible postmarketOS versions | `rustdesk-mobile-alpine-aarch64` | `rustdesk-mobile-alpine-x86_64` | `.apk` |
| Fedora 45 | `rustdesk-mobile-fedora-aarch64` | `rustdesk-mobile-fedora-x86_64` | `.rpm` |
| Arch Linux | — | `rustdesk-mobile-arch-x86_64` | `.pkg.tar.zst` |

On Debian, extract the archive and run `sh install.sh` from that folder. To choose explicitly, run `sh install.sh gtk` or `sh install.sh qt`. For Fedora use `sudo dnf install ./rustdesk-mobile-gtk-*.rpm`. On Arch use `sudo pacman -U ./rustdesk-mobile-gtk-*.pkg.tar.zst`. Replace `gtk` with `qt` for the Qt package. See the [Alpine notes](packaging/alpine/README.md) for APK signing and release compatibility.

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
