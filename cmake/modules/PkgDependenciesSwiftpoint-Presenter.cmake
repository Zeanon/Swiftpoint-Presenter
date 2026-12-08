list(APPEND _PkgDeps_Swiftpoint-Presenter_archlinux
  "qt6-base>=6.10"
  "qt6-declarative>=6.10"
  "qt6-wayland>=6.10"
  "layer-shell-qt>=6.7"
  "kconfig>=6.7"
  "kconfigwidgets>=6.7"
  "kcoreaddons>=6.7"
  "kdbusaddons>=6.7"
  "kglobalaccel>=6.7"
  "ki18n>=6.7"
  "kpipewire>=6.7"
  "knotifications>=6.7"
  "kwidgetsaddons>=6.7"
  "kwindowsystem>=6.7"
  "kxmlgui>=6.7"
  "libplasma>=6.7"
  "udev"
)

list(APPEND _PkgDepsMake_Swiftpoint-Presenter_archlinux
  "fakeroot" "awk" "cmake>=3.20" "extra-cmake-modules>=6.7" "gettext" "make" "lsb-release"
  "tar" "pkg-config" "qt6-shadertools>=6.10"
)

set(_PkgDeps_Swiftpoint-Presenter_debian "udev")
set(_PkgDeps_Swiftpoint-Presenter_ubuntu "udev")
set(_PkgDeps_Swiftpoint-Presenter_fedora "systemd-udev")
set(_PkgDeps_Swiftpoint-Presenter_opensuse "udev")

list(APPEND PkgDependencies_MAP_Swiftpoint-Presenter
  "archlinux::_PkgDeps_Swiftpoint-Presenter_archlinux"
  "arch::_PkgDeps_Swiftpoint-Presenter_archlinux"
  "debian::_PkgDeps_Swiftpoint-Presenter_debian"
  "ubuntu::_PkgDeps_Swiftpoint-Presenter_ubuntu"
  "fedora::_PkgDeps_Swiftpoint-Presenter_fedora"
  "opensuse::_PkgDeps_Swiftpoint-Presenter_opensuse"
  "opensuse-tumbleweed::_PkgDeps_Swiftpoint-Presenter_opensuse"
)

list(APPEND PkgDependenciesMake_MAP_Swiftpoint-Presenter
  "archlinux::_PkgDepsMake_Swiftpoint-Presenter_archlinux"
  "arch::_PkgDepsMake_Swiftpoint-Presenter_archlinux"
)
