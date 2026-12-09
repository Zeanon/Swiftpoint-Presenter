# Swiftpoint Presenter

## This Project is a fork of [Projecteur](https://github.com/gbin/Projecteur), aimed at the Swiftpoint Pen Grip mice. <br> This software is not official and I am in no way affiliated with SwiftPoint.

**A virtual laser pointer and live magnifier built for KDE Plasma presentations.**

[![Build status](https://github.com/Zeanon/Swiftpoint-Presenter/actions/workflows/ci-build.yml/badge.svg?branch=develop)](https://github.com/Zeanon/Swiftpoint-Presenter/actions/workflows/ci-build.yml?query=branch%3Adevelop)
![KDE Plasma 6.7+](https://img.shields.io/badge/KDE_Plasma-6.7%2B-1d99f3?logo=kde&logoColor=white)
![Wayland only](https://img.shields.io/badge/display-Wayland_only-5c6bc0)
[![MIT license](https://img.shields.io/badge/license-MIT-2ea44f)](./LICENSE.md)

Swiftpoint Presenter turns a Swiftpoint ProPoint into an
on-screen spotlight your audience can see in the room, in a screen share, and in
the recording. Point, magnify, change slides, run a timer, and keep everything
close at hand in Plasma.

[<img src="doc/screenshot-spot.png" alt="Swiftpoint Presenter highlighting and magnifying part of a presentation slide" width="900">](./doc/screenshot-spot.png)

> [!NOTE]
> The current development line requires **KDE Plasma 6.7 or newer**, **Qt 6.10
> or newer**, and a **Wayland session**. The previous Qt 5, X11, and
> cross-desktop codebase is maintained for critical fixes on the
> [`legacy/qt5`](https://github.com/Zeanon/Swiftpoint-Presenter/tree/legacy/qt5) branch.

## Why Swiftpoint Presenter?

- **Visible everywhere.** Unlike a physical laser, the spotlight appears in
  projectors, screen shares, and recordings.
- **Live magnification.** KWin and KPipeWire keep video, animation, and changing
  content moving inside the zoom area.
- **Made for Plasma.** Native system tray controls, global shortcuts,
  notifications, and multi-screen support feel at home on KDE.
- **Designed for presenting.** Save spotlight presets and assign one to each button of the
  ProPoint, for example laser pointer, spotlight and magnifier.
- **Useful without hardware.** Trigger the spotlight from a global shortcut for
  online demos and video calls.

## See it in action

### Magnify the content

Choose smooth scaling for images, edge-enhanced **Text and UI** mode for
documents and application demos, or pixel-perfect scaling for source pixels.
The zoom mode is saved with each spotlight preset.

[<img src="doc/screenshot-text-zoom.png" alt="Swiftpoint Presenter magnifying text and interface content with a sharp green-bordered spotlight" width="620">](./doc/screenshot-text-zoom.png)

### Stay in control from the Plasma panel

See connected presenters and their battery level, test the spotlight, switch
presets, start a presentation timer, and open preferences without breaking your
flow. The applet only shows up in the system tray while Swiftpoint Presenter is running.

[<img src="doc/screenshot-traymenu.png" alt="Swiftpoint Presenter Plasma applet showing a connected Logitech Spotlight 2 and quick controls" width="480">](./doc/screenshot-traymenu.png)

### Make the spotlight yours

Tune the shape, shade, zoom, cursor, border, multi-screen behavior, and presets
with native KDE controls.

[<img src="doc/screenshot-settings.png" alt="Swiftpoint Presenter preferences with spotlight shape, shade, zoom, cursor, border, and preset controls" width="620">](./doc/screenshot-settings.png)

## Install

Stable releases provide source, Arch Linux, Fedora, openSUSE Tumbleweed,
Debian testing, and Ubuntu packages on the
[GitHub Releases page](https://github.com/Zeanon/Swiftpoint-Presenter/releases). The install
step is important: KWin grants zoom access using Swiftpoint Presenter's installed desktop
metadata, and the presenter needs the installed udev rules.

### Arch Linux and Arch-based distributions

Install [`just`](https://github.com/casey/just), then use the included packaging
workflow. It installs missing build dependencies, creates a native package, and
installs it with `pacman`.

```sh
sudo pacman -S --needed just
git clone https://github.com/Zeanon/Swiftpoint-Presenter.git
cd Swiftpoint-Presenter
just install
```

### Other distributions

Install the [build dependencies](./CONTRIBUTING.md#requirements), then:

```sh
git clone https://github.com/Zeanon/Swiftpoint-Presenter.git
cd Swiftpoint-Presenter
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DPACKAGE_TARGETS=OFF
cmake --build build --parallel
sudo cmake --install build
sudo udevadm control --reload-rules
sudo udevadm trigger
```

Or run `./install.sh` from the source tree, which does the same steps.

Reconnect the presenter after installing, then launch **Swiftpoint Presenter** from the
application menu. It starts without a window and shows up in the system tray;
starting it again while it is running opens the preferences.

## Your first minute

1. Open the Swiftpoint Presenter applet in the Plasma system tray.
2. Confirm that your presenter appears under **Connected presenters**.
3. Select **Test Spotlight** to try the current look.
4. Open **Preferences** to adjust the spotlight or assign presets to the buttons.
5. Optionally assign **Toggle Spotlight** under **Preferences → Shortcuts** for
   keyboard-only use.

The applet can also start a presentation timer immediately or on the next button
press. While it runs, the panel badge shows the remaining minutes. The battery level of Bluetooth presenters is
read from the standard Bluetooth battery service.

### Presets on buttons

Under **Preferences → Devices** every button of the ProPoint gets a saved preset,
for example the laser pointer on the front button, the spotlight on the middle
button and the magnifier on the back button. The preset is applied as soon as the
button is held. The preset of the **front button is also the default preset**: it
is loaded when the ProPoint moves without holding another button, and again when a
held button is released. By default the overlay stays until a button is pressed;
alternatively it ends after a configurable timeout without movement.

### Swiftpoint ProPoint

The ProPoint works over Bluetooth and with its USB dongle. In presenter mode (in
the air) a held middle button sends Ctrl+P, a held back button Ctrl+L, and releasing
a held button sends Ctrl+A; Swiftpoint Presenter uses these keys for the presets and does not
forward them. The front button only enables motion and sends no event. The device
does not report whether it is in mouse or presenter mode, so the overlay also
appears when you move the ProPoint as a mouse. Assign **Enable/Disable Overlay** to a
global shortcut to switch the overlay off while using it as a mouse.

## Supported device

| Device | Connection | Device ID |
| --- | --- | --- |
| Swiftpoint ProPoint | USB dongle / Bluetooth | `214e:0004` / `214e:0010` |

Swiftpoint Presenter can also accept an additional device at runtime with
`--additional-device VENDOR:PRODUCT`; it is then handled like the ProPoint without
its button presets. See `swiftpoint-presenter --help` for details.

## Need help?

- **Presenter not detected?** Run `swiftpoint-presenter --device-scan`. A detected device
  that is not readable or writable usually means the udev rules are missing or
  stale.
- **Zoom not working?** Confirm that Swiftpoint Presenter is installed—not run only from
  the build directory—and that the session is KDE Plasma on Wayland.
- **Applet missing?** Check that Swiftpoint Presenter is running and enabled in the Plasma
  system tray configuration. The applet hides itself while Swiftpoint Presenter is not
  running, and with `--hide-systray-icon`.

The [troubleshooting guide](./doc/TROUBLESHOOTING.md) has detailed checks. If the
problem remains, [open an issue](https://github.com/Zeanon/Swiftpoint-Presenter/issues)
with the output of `swiftpoint-presenter --fullversion` and `swiftpoint-presenter --device-scan`.

## Documentation

- [User guide](./doc/USER-GUIDE.md) — presets, zoom modes, button presets,
  shortcuts, timers, and device-free use
- [Troubleshooting](./doc/TROUBLESHOOTING.md) — display, zoom, device access, and
  system tray diagnostics
- [Changelog](./doc/CHANGELOG.md)
- [Contributing and development setup](./CONTRIBUTING.md)
- Command-line reference: `man swiftpoint-presenter`

## About Swiftpoint Presenter

Swiftpoint Presenter was created by Jahn Fuchs and transferred to Guillaume Binet in 2026.
The current development line adds a native Plasma 6 experience, a
Wayland-native overlay and live zoom pipeline.
Please report problems in the [Swiftpoint Presenter issue tracker](https://github.com/Zeanon/Swiftpoint-Presenter/issues).

## License

Swiftpoint Presenter is available under the [MIT License](./LICENSE.md).

Copyright © 2018–2021 Jahn Fuchs. Current development copyright © 2026
Guillaume Binet and Swiftpoint Presenter contributors.
