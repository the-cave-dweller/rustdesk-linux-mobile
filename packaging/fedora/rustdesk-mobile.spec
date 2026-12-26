# Run rpmbuild --build-in-place in the source tree, once per interface.
%{!?ui: %global ui gtk}
%if "%{ui}" != "gtk" && "%{ui}" != "qt"
%{error:Choose gtk or qt for ui}
%endif
%global debug_package %{nil}
%global _lto_cflags %{nil}
%global _vpath_builddir build-rpm-%{ui}
%global app_id io.github.the_cave_dweller.RustDeskMobile

# The executable and its private Rust library are in the same RPM. Keep all
# other ELF dependencies, including the codecs used by the library.
%global __provides_exclude ^librustdesk[.]so.*$
%global __requires_exclude ^librustdesk[.]so.*$

Name:           rustdesk-mobile-%{ui}
Version:        %(cat VERSION)
Release:        1%{?dist}
License:        AGPL-3.0-only AND Apache-2.0
URL:            https://github.com/the-cave-dweller/rustdesk-linux-mobile
ExclusiveArch:  aarch64 x86_64

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  meson >= 1.0
BuildRequires:  ninja-build
BuildRequires:  pkgconf-pkg-config
BuildRequires:  systemd-rpm-macros
BuildRequires:  desktop-file-utils
BuildRequires:  add-determinism
BuildRequires:  linkdupes
BuildRequires:  pkgconfig(gio-unix-2.0) >= 2.70
BuildRequires:  pkgconfig(nlohmann_json) >= 3.10
BuildRequires:  pkgconfig(vterm) >= 0.2
BuildRequires:  pkgconfig(gstreamer-app-1.0) >= 1.20
BuildRequires:  pkgconfig(gstreamer-video-1.0)
BuildRequires:  pkgconfig(zbar)
BuildRequires:  pkgconfig(libqrencode)

# Build the core once with backend/build.sh before building either RPM.
BuildRequires:  rust >= 1.97
BuildRequires:  cargo >= 1.97
BuildRequires:  git-core
BuildRequires:  python3
BuildRequires:  clang
BuildRequires:  clang-libs
BuildRequires:  cmake
BuildRequires:  make
BuildRequires:  nasm
BuildRequires:  patchelf
BuildRequires:  pkgconfig(alsa)
BuildRequires:  pkgconfig(libpulse-simple)
BuildRequires:  pkgconfig(opus)
BuildRequires:  pkgconfig(vpx)
BuildRequires:  pkgconfig(aom)
BuildRequires:  pkgconfig(libyuv)
BuildRequires:  pkgconfig(x11)
BuildRequires:  pkgconfig(xcb-randr)
BuildRequires:  pkgconfig(xcb-shape)
BuildRequires:  pkgconfig(xcb-shm)
BuildRequires:  pkgconfig(xcb-xfixes)
BuildRequires:  pkgconfig(xfixes)
BuildRequires:  pkgconfig(xi)
BuildRequires:  pkgconfig(xtst)
BuildRequires:  pkgconfig(xkbcommon)
BuildRequires:  pkgconfig(pam)
BuildRequires:  pkgconfig(openssl)
BuildRequires:  pkgconfig(dbus-1)

%if "%{ui}" == "gtk"
Summary:        Remote desktop for Linux phones (GTK 4 and libadwaita)
BuildRequires:  pkgconfig(gtk4) >= 4.14
BuildRequires:  pkgconfig(epoxy)
BuildRequires:  pkgconfig(libadwaita-1) >= 1.5
BuildRequires:  /usr/bin/glib-compile-resources
BuildRequires:  /usr/bin/xmllint
Requires:       librsvg2%{?_isa}
Conflicts:      rustdesk-mobile-qt
%else
Summary:        Remote desktop for Linux phones (Qt 6 Quick)
BuildRequires:  cmake(Qt6Core) >= 6.4
BuildRequires:  cmake(Qt6Quick) >= 6.4
BuildRequires:  cmake(Qt6QuickControls2) >= 6.4
BuildRequires:  cmake(Qt6Svg) >= 6.4
# The QML modules and platform and image plugins are loaded at runtime.
Requires:       qt6-qtbase-gui%{?_isa} >= 6.4
Requires:       qt6-qtdeclarative%{?_isa} >= 6.4
Requires:       qt6-qtsvg%{?_isa} >= 6.4
Conflicts:      rustdesk-mobile-gtk
%endif
Requires:       ca-certificates
Requires:       hicolor-icon-theme
Requires:       pipewire-gstreamer%{?_isa}
Requires:       gstreamer1-plugins-base%{?_isa}
Requires:       polkit
Requires:       procps-ng
Requires:       systemd
Recommends:     gstreamer1-plugins-good%{?_isa}
Recommends:     gstreamer1-plugins-bad-free%{?_isa}
Recommends:     xdg-desktop-portal
Recommends:     libxdo%{?_isa}
Provides:       rustdesk-mobile = %{version}-%{release}
Conflicts:      rustdesk

%description
Control remote devices, transfer files, open terminals and share the
screen of a Linux phone. This independent client uses the RustDesk core.
The GTK and Qt packages share the same executable name and service unit.
Install one interface at a time.

%prep

%build
test -s build-core/librustdesk.so
%meson -Dui=%{ui} -Dcore="$PWD/build-core"
%meson_build

%install
%meson_install

%check
%meson_test --timeout-multiplier 4
desktop-file-validate %{buildroot}%{_datadir}/applications/%{app_id}.desktop
program=%{buildroot}%{_bindir}/rustdesk
core=%{buildroot}%{_libdir}/rustdesk-mobile/librustdesk.so
test "$(patchelf --print-rpath "$program")" = "%{_libdir}/rustdesk-mobile"
patchelf --print-needed "$program" | grep -Fx librustdesk.so
test "$(patchelf --print-soname "$core")" = librustdesk.so
test -z "$(patchelf --print-rpath "$core")"
for codec in libvpx libaom libyuv libopus; do
    patchelf --print-needed "$core" | grep -E "^${codec}[.]so[.]"
done

%post
%systemd_post rustdesk.service

%preun
%systemd_preun rustdesk.service

%postun
%systemd_postun rustdesk.service

%files
%license LICENSE
%doc debian/copyright
%{_bindir}/rustdesk
%{_libdir}/rustdesk-mobile/
%{_unitdir}/rustdesk.service
%{_datadir}/applications/%{app_id}.desktop
%{_datadir}/metainfo/%{app_id}.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/%{app_id}.svg
