<p align="center"><img src="data/icons/app.svg" width="88" alt=""></p>

# RustDesk Mobile para Linux

[English](README.md) · [Paquetes](https://github.com/the-cave-dweller/rustdesk-linux-mobile/releases/latest) · [Conexión por relay](docs/RELAY.es.md)

Controla una computadora desde un teléfono Linux con gestos, ratón virtual o joystick en pantalla. Elige **GTK 4 con libadwaita** para Phosh y GNOME o **Qt 6 Quick** para Plasma Mobile y Plasma. Ambas interfaces comparten sesiones, libreta de direcciones y ajustes.

Este fork comunitario usa el [núcleo de RustDesk 1.5.5](https://github.com/rustdesk/rustdesk/tree/1.5.5) con un [puente nativo](backend/README.md). La rama `main` contiene el cliente móvil. La rama `master` conserva el código original de RustDesk. El proyecto móvil es independiente del equipo oficial.

## Elegir un paquete

Descarga **un solo paquete** de la [última versión](https://github.com/the-cave-dweller/rustdesk-linux-mobile/releases/latest). GTK y Qt usan el mismo ejecutable `rustdesk` y pueden sustituir la instalación de escritorio.

| Sistema | ARM64 | x86-64 | Formato |
| --- | --- | --- | --- |
| Debian 13 y versiones compatibles de FuriOS | `arm64` | `amd64` | `.deb` |
| Alpine 3.25 y versiones compatibles de postmarketOS | `aarch64` | `x86_64` | `.apk` |
| Fedora 45 | `aarch64` | `x86_64` | `.rpm` |
| Arch Linux | — | `x86_64` | `.pkg.tar.zst` |

Para un FuriPhone con Phosh, elige el paquete GTK que termina en `arm64.deb`. En Debian o FuriOS descarga también `install.sh` junto al paquete. Guarda `SHA256SUMS` en la misma carpeta y ejecuta ahí `sha256sum --check --ignore-missing SHA256SUMS`. Verifica que cada archivo descargado pase la comprobación antes de instalar.

- Debian y FuriOS — `sh install.sh gtk` o `sh install.sh qt`
- Fedora — `sudo dnf install ./rustdesk-mobile-gtk-*.rpm`
- Arch — `sudo pacman -U ./rustdesk-mobile-gtk-*.pkg.tar.zst`
- Alpine y postmarketOS — consulta las [instrucciones de firma e instalación de APK](packaging/alpine/README.md).

Para Qt en Fedora o Arch, sustituye `gtk` por `qt`. Las [compilaciones de desarrollo](https://github.com/the-cave-dweller/rustdesk-linux-mobile/actions/workflows/build.yml) incluyen ambas variantes en un archivo.

## Conexión

Escribe el ID del equipo remoto y espera a que se autorice el acceso. Si falla el intento directo y el móvil pierde contacto con el servidor de ID, pulsa **Conectar a través de relay**. Para usar esa ruta desde el inicio, agrega `/r` al ID, por ejemplo `123456789/r`.

El cliente admite archivos, terminales, chat, atajos de teclado, servidores privados y libretas de direcciones. Puede usar aceleración de video con GStreamer si el dispositivo tiene un decodificador compatible. La captura y el control de la pantalla dependen de los permisos y portales del escritorio.

## Compilar

En Debian 13 instala Rust 1.97 o una versión posterior compatible con Cargo. Desde la raíz del proyecto ejecuta lo siguiente.

```sh
sudo apt install git ca-certificates devscripts equivs build-essential cmake clang libclang-dev nasm pkgconf libxml2-utils
sudo mk-build-deps --install --remove debian/control
STATIC_VPX_PREFIX=/usr backend/build.sh
dpkg-buildpackage -us -uc -b
```

Para compilar una sola interfaz, después de generar el núcleo sustituye el último comando por los siguientes. Cambia a `-Dui=qt` para Qt Quick.

```sh
meson setup build -Dui=gtk
meson compile -C build
meson test -C build --print-errorlogs
```

Consulta las [recetas para cada distribución](packaging/README.md) y las [pruebas realizadas](docs/STATUS.md).

## Licencia

[AGPL-3.0-only](LICENSE). Consulta las [atribuciones](debian/copyright) y los [créditos de los iconos](data/icons/README.md).
