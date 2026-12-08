// Frame around the preview area of the presentation mode (one window per screen), to check and
// adjust the area. Clicks go through it.
import QtQuick
import QtQuick.Window

Window {
    id: frameWindow

    property point screenOrigin // global position of the screen this window covers
    readonly property rect area: Settings.mirrorSourceRect
    readonly property int lineWidth: 2

    flags: Qt.FramelessWindowHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
    color: "transparent"

    // Drawn around the area: the inner edge of the line is the border of the area.
    Rectangle {
        visible: frameWindow.area.width > 0 && frameWindow.area.height > 0
        x: frameWindow.area.x - frameWindow.screenOrigin.x - frameWindow.lineWidth
        y: frameWindow.area.y - frameWindow.screenOrigin.y - frameWindow.lineWidth
        width: frameWindow.area.width + 2 * frameWindow.lineWidth
        height: frameWindow.area.height + 2 * frameWindow.lineWidth
        color: "transparent"
        border { color: "#ff3b30"; width: frameWindow.lineWidth }
    }
}
