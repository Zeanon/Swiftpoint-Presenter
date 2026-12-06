# Swiftpoint Presenter user guide

This guide covers the controls you are likely to set once and rely on during
every presentation. For installation and the product overview, start with the
[README](../README.md).

## Everyday workflow

Launch Swiftpoint Presenter from the application menu. It starts without a window; starting it
again while it is running opens its preferences. During
normal use, its Plasma system tray applet shows connected presenters, including
their battery level, and provides quick access to:

- the current spotlight preset;
- **Test Spotlight**;
- presentation timer controls;
- preferences, About, and Quit.

Connection, battery, access-error, and timer notifications use Plasma's native
notification system. Customize them under **System Settings → Notifications →
Applications → Swiftpoint Presenter**.

Swiftpoint Presenter stores its settings in `~/.config/swiftpoint-presenterrc`.

## Spotlight and presets

Under **Preferences → Spotlight**, you can configure:

- spotlight size, shape, and rotation;
- shade color and opacity;
- center-dot appearance and fading trail, plus the spotlight border;
- cursor appearance;
- zoom level and content type;
- multi-screen behavior.

Save combinations as presets when different situations need different treatment:
for example, a small dot for slides, a large text magnifier for a code demo, and
a borderless highlight for video.

Presets are ordered alphabetically when Swiftpoint Presenter starts. Prefix names with
numbers if you want a fixed cycle order, such as `1 Slides`, `2 Demo`, and
`3 Questions`.

## Live zoom modes

Zoom uses a low-latency stream from KWin through KPipeWire. Videos, animations,
and other changing desktop content continue updating inside the magnifier.

| Mode | Best for | Behavior |
| --- | --- | --- |
| **Smooth (images)** | Photographs, video, gradients, and mixed content | Bilinear filtering produces continuous tones and few scaling artifacts. |
| **Text and UI** | Documents, terminals, diagrams, and application controls | Smooth scaling plus bounded edge enhancement makes interface details easier to read. |
| **Pixel-perfect** | Pixel art, source-pixel inspection, and debugging | Nearest-neighbor scaling preserves captured pixel values; text may look blocky. |

The selected mode is stored in each preset. **Text and UI** improves the captured
raster; it cannot recover font outlines or rerender text as vectors.

Live zoom requires Swiftpoint Presenter to be installed. KWin uses the installed desktop
metadata to authorize its restricted capture interfaces, so a binary launched
only from the build directory cannot use the normal zoom path.

## Global shortcuts and device-free use

Swiftpoint Presenter registers native KDE global actions for:

- toggling the spotlight;
- enabling or disabling the overlay (no spotlight appears while it is disabled);
- opening preferences;
- starting or resetting the presentation timer;
- selecting the next or previous preset.

No key combinations are assigned by default. Set them under **Preferences →
Shortcuts** or **System Settings → Keyboard → Shortcuts → Swiftpoint Presenter**.

This also makes Swiftpoint Presenter useful without presenter hardware: assign **Toggle
Spotlight**, then use it while sharing your screen in a meeting or recording a
demo.

## Presentation timer

The system tray applet can start the timer immediately or arm it for the next
presenter button press. While it runs, the panel icon shows the remaining
minutes and its tooltip shows the precise countdown.

## Button presets

Under **Preferences → Devices** you assign a saved preset to each button of the
Swiftpoint ProPoint:

| Button | Behavior |
| --- | --- |
| Front | Default preset: used when the pointer moves without holding another button, and again after a held button is released. |
| Middle | Preset is applied while the button is held (the ProPoint sends Ctrl+P). |
| Back | Preset is applied while the button is held (the ProPoint sends Ctrl+L). |

Swiftpoint Presenter grabs the ProPoint events and forwards everything it does not use
through a virtual uinput device. Starting with `--disable-uinput` disables event
grabbing and with it the button presets.

The **cursor speed** scales the pointer movement of the ProPoint while the overlay is
enabled (100 % = unchanged, below 100 % slower, above 100 % faster). With the overlay
disabled the movement is passed on unchanged.

The **timeout** is the time without movement after which the spotlight ends while
the default preset is active. When a held button is released in presenter mode the
ProPoint sends Ctrl+A; Swiftpoint Presenter uses it to return to the default preset right
away and does not forward it. The device does not report whether it is in mouse
or presenter mode, so the overlay also appears in mouse mode.

## Command-line control

Swiftpoint Presenter can control an already running instance from scripts. Common examples:

```sh
swiftpoint-presenter --command spot=toggle
swiftpoint-presenter --command settings=show
swiftpoint-presenter --command preset="2 Demo"
```

Run `swiftpoint-presenter --help-all` or `man swiftpoint-presenter` for the complete command and
property reference.
