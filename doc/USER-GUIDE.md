# Swiftpoint Presenter user guide

This guide covers the controls you are likely to set once and rely on during
every presentation. For installation and the product overview, start with the
[README](../README.md).

## Everyday workflow

Launch Swiftpoint Presenter from the application menu. It starts without a window; starting it
again while it is running opens its preferences. During
normal use, its Plasma system tray applet shows connected presenters, including
their battery level, and provides quick access to:

- the current overlay preset;
- **Show Overlay**;
- presentation timer controls;
- preferences, About, and Quit.

The tray icon is red while the overlay is enabled and white while it is disabled.

While a ProPoint is connected and the overlay is enabled, KWin's **Shake Cursor** effect
is switched off, so that pointing does not enlarge the cursor.

Connection, battery, access-error, and timer notifications use Plasma's native
notification system. Customize them under **System Settings → Notifications →
Applications → Swiftpoint Presenter**. The messages for a connected or disconnected
presenter can also be switched off with the bell button under **Preferences →
Devices** or next to **Connected presenters** in the system tray applet.

Swiftpoint Presenter stores its settings in `~/.config/swiftpoint-presenterrc`.

## Overlay and presets

Under **Preferences → Overlay**, you can configure:

- spot size, shape, and rotation;
- shade color and opacity;
- center-dot appearance and fading trail, plus the spot border;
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

- showing and hiding the overlay;
- enabling or disabling the overlay (it does not appear while it is disabled);
- switching the highlighter on and off, and typing a text note;
- opening preferences;
- starting or resetting the presentation timer;
- selecting the next or previous preset.

No key combinations are assigned by default. Set them under **Preferences →
Shortcuts** or **System Settings → Keyboard → Shortcuts → Swiftpoint Presenter**.

This also makes Swiftpoint Presenter useful without presenter hardware: assign **Toggle
Overlay**, then use it while sharing your screen in a meeting or recording a
demo.

## Highlighter

The highlighter draws on the screen. It is independent of the overlay and its presets: switch it
on and off with the global shortcut **Enable/Disable Highlighter** (or
`swiftpoint-presenter --command highlighter=toggle`). While it is on it takes all clicks and no
overlay appears.

| | Draw | Erase |
| --- | --- | --- |
| Mouse, trackpad | drag with the left button | drag with the right button |
| ProPoint | hold the middle button and move | hold the back button and move |

The system tray applet has **Draw**, **Text Note** and **Remove All** under **Highlighter**.
The highlighter covers the panel, so when it is started with **Draw** a button **End
highlighter** at the top of the screen switches it off.

Holding the front button only moves the pointer. Erasing removes whole lines and text notes.

Drawings and notes stay on the screen when the highlighter is switched off, also when the slide is
changed; clicks then reach the windows below again. They disappear when you erase them, with the
global shortcut **Remove All Drawings and Notes** (or
`swiftpoint-presenter --command highlighter=clear`), or when the application quits. In
presentation mode what is drawn over the slide preview also appears on the presentation screen.
While the highlighter is on, the scroll wheel (also that of the ProPoint, whatever it is set to
send otherwise) makes the lines thicker or thinner.
Color, line width and opacity are set under **Preferences → Highlighter**. In presentation mode
they apply to the presentation screen, as with the spot: what you draw or type over the slide
preview appears smaller there, in the same proportion to the slide.

## Text notes

**Add Text Note** (global shortcut, or `swiftpoint-presenter --command highlighter=note`) opens a
note next to the pointer, also while the highlighter is off. Type it (Return starts a new line),
then click to place it; **Esc** or a right click drops it. While you type, the keyboard and the
clicks belong to the note. Afterwards everything is as before: clicks reach the windows below,
or the highlighter stays on if it was.

Placed notes behave like drawings: erase them with the highlighter or remove everything with
**Remove All Drawings and Notes**. Text color, background and border color with their opacity, the border width, the
opacity of the whole note and
the text size are set under **Preferences → Text Notes**. With a background or border opacity above 0 % (the default
is 0 %) the note gets a box with round corners.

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

With **Keep the overlay visible until a button is pressed** (default) the overlay stays when the
pointer stops moving. Holding the middle or back button shows its preset, which also stays
when the button is released, until the pointer is moved again (front button): then the
default preset is shown.

Briefly pressing one of the three buttons ends the overlay. By default that press does
nothing else (**The press that ends overlay or highlighter does nothing else**); without that option it
also reaches the presentation:

| Button | pressed briefly sends |
|---|---|
| front | left click |
| middle | Arrow Up |
| back | right click |

With **A short press of a button ends the highlighter** (off by default) a short press also
switches the highlighter off, while holding the middle or back button still draws and erases.
Whether that press does anything else is set by the same option as for the overlay. Note that
the front button is a left click: dragging with it no longer draws.

In presentation mode with the pointer over the slide preview, Impress changes no slides on
these, so the buttons send the page keys there: front Page Down (next slide), middle and
back Page Up (previous slide). Each button can be set under **Preferences → Devices** to
**(unchanged)**, **(none)** (the press does nothing there), next slide (Page Down), previous
slide (Page Up), one of the arrow keys, or one of these actions:

- **Toggle highlighter**: a short press over the slide preview switches the highlighter on,
  and the next one there switches it off again.
- **Add text note**: starts a new text note.
- **Remove all drawings and notes**.
- **Toggle overlay**: shows the overlay, or hides it again, like the shortcut of the same name.
  It does nothing while the overlay is disabled. While the highlighter is on, the press draws,
  or ends the highlighter if **A short press of a button ends the highlighter** is set.

With the pointer elsewhere the button works as usual.
With **Also while a presentation runs, wherever the pointer is** these settings apply to all
devices during the whole presentation, not only over the slide preview. The presentation has
to be detected for that (an application of the presentation mode whose condition is met).

In presentation mode the scroll wheel can send keys too: **Preferences → Devices** sets
wheel up and wheel down to the same choices, one key per notch. By default it scrolls as
usual.
With **Also while a presentation runs, outside the presentation mode** the wheel does this
during a detected presentation also without presentation mode, e.g. with one screen.

A click with another mouse ends the overlay too, but does not reach the window below. Other
keys leave the overlay.

Without this option the overlay ends without movement: the **timeout** is that time while
the default preset is active. When a held button is released in presenter mode the
ProPoint sends Ctrl+A; Swiftpoint Presenter uses it to return to the default preset right
away and does not forward it. The device does not report whether it is in mouse
or presenter mode, so the overlay also appears in mouse mode.

A disabled overlay stays disabled, also after a restart: neither moving the pointer nor the
buttons switch it on. **Show Overlay** in the applet still shows it, until **Hide Overlay**, a
click or a button press ends it.

The battery level of the selected device is shown next to the device list, if the
device reports it (Bluetooth).

**Defaults** resets the button presets, this option, the timeout and the cursor speed of the
selected device after a confirmation. The saved presets themselves are kept.

## Presentation mode

For presenting on a second screen with a presenter view (for example LibreOffice
Impress): the spot you move over the slide preview on your own screen also appears
at the same place of the slide on the presentation screen. Spot, magnifier and
laser pointer have their configured size there; over the preview they are shown smaller, as
much as the preview is smaller than the slide.

1. Use the two screens in extended (not mirrored) mode and start the slide show.
2. Under **Preferences → Presentation** choose the presentation screen. **None** resets it.
3. Click **Select preview area…** and drag a rectangle tightly around the current
   slide in the presenter view. An existing area is shown as a frame: drag it to move it,
   drag its handles to resize it, or draw a new one. The arrow keys move it by one pixel, with
   Shift they resize it, with Ctrl in steps of ten. With the pointer on an edge or corner they
   move that edge; it is marked and stays selected until you move the pointer. Apply with **Done**, Enter or a double
   click; Escape, a right click or switching to another window cancels (the preferences then
   appear behind that window). With the ProPoint hold the middle button to drag.
4. Enable presentation mode. The global shortcut **Enable/Disable Presentation
   Mode** switches it too.

Presentation mode can also switch itself on: enable **Enable automatically for these
applications** and add the applications (**Add…** offers the recently used ones, or enter
a window class; part of a name is enough). Each application has its own condition:

- **Presentation running** (default): its window is in the foreground and a presentation
  is running. The program has to block the screen locking for that, which LibreOffice
  Impress does during a slide show. Plasma reports this a few seconds after the start.
- **Fullscreen**: one of its windows is fullscreen while one of its windows has the focus, for
  example a PDF viewer or slides in a browser. So the slide show counts also while its preview
  window is in the foreground. Any other fullscreen content of that program counts too.
- **In foreground**: its window is in the foreground.

Presentation mode is switched off again when the condition is no longer met. It only
switches on with extended screens, not with a single or duplicated screen, and nothing is
detected while no ProPoint is connected. This uses a small KWin script that is loaded
while the option is enabled.

The preview area and the presentation screen are also detected automatically when the
automatic mode switches on: the slide on the presentation screen is searched in a
screenshot of the other screen. If it is not found, the current values stay. Switch off
**Detect the preview area automatically** to keep an area and screen you have set
yourself. **Detect automatically** does the same search on request. Slides without any
content (for example completely black) cannot be located; steps 2 and 3 above set the area
by hand.

The entries **LibreOffice Impress** (also windows that only report `soffice`), **OpenOffice
Impress**, **SoftMaker Presentations**, **ONLYOFFICE**, **Okular** and **pdfpc** of the
application list cannot be removed; choose **Disabled** to switch one off. ONLYOFFICE uses one
program for all documents. SoftMaker Presentations does not block the screen locking, so it
has no **Presentation running** and starts with **Fullscreen**. If **Presentation running** does
not react for another application, choose **Fullscreen**.

**Automatically enable the overlay** switches the overlay on, if it was off, and off again
afterwards, unless you switched it yourself in the meantime:

- **Never** (default).
- **While presentation mode is on**, also when the automatic mode switches it on.
- **While a presentation is running**: while one of the applications of the automatic mode
  meets its condition (by default a running presentation). This needs neither presentation
  mode nor the automatic mode, so it also works with a single or duplicated screens.

The number fields next to **Select preview area…** show the area as position (X, Y),
width and height in desktop coordinates. Change them to adjust it by hand; without an
area it is set as soon as width and height are not zero.
**Show frame** draws a frame around the area on the screen while you do this.
**Reset** removes the selected area.

With **Keep spot, highlighter and pointer inside the preview area** (on by default) the ProPoint
cannot leave the preview while presentation mode is on, also while you highlight or type a
note. With the automatic mode (see
below) this applies only while one of its applications is in the foreground, so
switching to another window releases it. Without the automatic mode it always applies:
switch presentation mode off with its shortcut to use the ProPoint elsewhere. It never
applies while the preferences have the focus. Other mice and the touchpad are not
limited.

The system tray applet offers the same settings: tick **Presentation mode** to switch it
and open the arrow next to it for the rest.

**Defaults** on the Presentation page resets all settings of the presentation mode,
including the preview area, after a confirmation.

Select the area again if the presenter view layout or the screen arrangement changes.

## Command-line control

Swiftpoint Presenter can control an already running instance from scripts. Common examples:

```sh
swiftpoint-presenter --command spot=toggle
swiftpoint-presenter --command settings=show
swiftpoint-presenter --command preset="2 Demo"
```

Run `swiftpoint-presenter --help-all` or `man swiftpoint-presenter` for the complete command and
property reference.
