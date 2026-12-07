// Fullscreen selection of the preview area for the presentation mode (one window per screen).
import QtQuick
import QtQuick.Window

Window {
    id: selector

    property point screenOrigin // global position of the screen this window covers
    signal selected(int areaX, int areaY, int areaWidth, int areaHeight)
    signal cancelled()

    flags: Qt.FramelessWindowHint
    color: "#60000000"

    Shortcut {
        sequence: "Escape"
        onActivated: selector.cancelled()
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 40
        color: "white"
        font.pixelSize: 22
        text: qsTr("Drag a rectangle around the slide preview. Right click or Escape cancels.")
    }

    Rectangle {
        id: frame
        visible: area.dragging
        color: "#303daee9"
        border { color: "#3daee9"; width: 2 }
        x: Math.min(area.startX, area.mouseX)
        y: Math.min(area.startY, area.mouseY)
        width: Math.abs(area.mouseX - area.startX)
        height: Math.abs(area.mouseY - area.startY)
    }

    MouseArea {
        id: area
        property real startX: 0
        property real startY: 0
        property bool dragging: false

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.CrossCursor
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) { selector.cancelled(); return }
            startX = mouse.x; startY = mouse.y; dragging = true
        }
        onReleased: {
            if (!dragging) return
            dragging = false
            if (frame.width > 20 && frame.height > 20) {
                selector.selected(selector.screenOrigin.x + frame.x, selector.screenOrigin.y + frame.y,
                                  frame.width, frame.height)
            }
        }
    }
}
