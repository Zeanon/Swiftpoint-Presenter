// Fullscreen selection of the preview area for the presentation mode (one window per screen).
// The current area can be moved and resized with the mouse, or a new one is drawn.
import QtQuick
import QtQuick.Window

Window {
    id: selector

    property point screenOrigin // global position of the screen this window covers
    property rect box // the area in this window, empty if it is on another screen
    readonly property bool hasBox: box.width > 0 && box.height > 0
    readonly property int minimumSize: 20
    readonly property int grip: 14 // distance at which an edge or corner is grabbed
    signal started() // a new area is drawn here: the other windows drop theirs
    signal selected(int areaX, int areaY, int areaWidth, int areaHeight)
    signal cancelled()

    flags: Qt.FramelessWindowHint
    color: "#60000000"

    function confirm() {
        if (hasBox) {
            selected(screenOrigin.x + Math.round(box.x), screenOrigin.y + Math.round(box.y),
                     Math.round(box.width), Math.round(box.height))
        }
    }

    // What dragging from this position does: "draw", "move" or the grabbed edges, e.g. "lt".
    function actionAt(x, y) {
        if (!hasBox || x < box.x - grip || x > box.x + box.width + grip
                || y < box.y - grip || y > box.y + box.height + grip) {
            return "draw"
        }
        // The nearer edge, so that a small area can still be resized on both sides.
        const left = Math.abs(x - box.x), right = Math.abs(x - box.x - box.width)
        const top = Math.abs(y - box.y), bottom = Math.abs(y - box.y - box.height)
        const edges = (left <= grip && left <= right ? "l" : right <= grip ? "r" : "")
            + (top <= grip && top <= bottom ? "t" : bottom <= grip ? "b" : "")
        return edges || "move"
    }

    function cursorFor(action) {
        switch (action) {
        case "move": return Qt.SizeAllCursor
        case "l": case "r": return Qt.SizeHorCursor
        case "t": case "b": return Qt.SizeVerCursor
        case "lt": case "rb": return Qt.SizeFDiagCursor
        case "rt": case "lb": return Qt.SizeBDiagCursor
        default: return Qt.CrossCursor
        }
    }

    // The edges the pointer was last moved onto, e.g. "lt". They stay selected when the arrow
    // keys move them away from the pointer.
    property string edges: ""
    function selectEdges(x, y) {
        const action = actionAt(x, y)
        edges = action === "draw" || action === "move" ? "" : action
    }

    // Arrow keys move the selected edges by one pixel. Without a selected edge they move the
    // area, with Shift its right or bottom edge. With Ctrl in steps of ten.
    Item {
        focus: true
        Keys.onPressed: (event) => {
            const directions = { [Qt.Key_Left]: [-1, 0], [Qt.Key_Right]: [1, 0],
                                 [Qt.Key_Up]: [0, -1], [Qt.Key_Down]: [0, 1] }
            const direction = directions[event.key]
            if (!direction || !selector.hasBox) return
            const step = event.modifiers & Qt.ControlModifier ? 10 : 1
            const dx = direction[0] * step, dy = direction[1] * step
            if (selector.edges) {
                selector.moveEdges(selector.edges, selector.box, dx, dy)
            } else {
                selector.nudge(dx, dy, event.modifiers & Qt.ShiftModifier)
            }
            event.accepted = true
        }
    }

    function moveEdges(which, from, dx, dy) {
        let left = from.x, right = from.x + from.width
        let top = from.y, bottom = from.y + from.height
        // An area that is smaller already (typed in) must not jump to the minimum.
        const minWidth = from.width < minimumSize ? 1 : minimumSize
        const minHeight = from.height < minimumSize ? 1 : minimumSize
        if (which.includes("l")) left = Math.max(0, Math.min(left + dx, right - minWidth))
        if (which.includes("r")) right = Math.min(width, Math.max(right + dx, left + minWidth))
        if (which.includes("t")) top = Math.max(0, Math.min(top + dy, bottom - minHeight))
        if (which.includes("b")) bottom = Math.min(height, Math.max(bottom + dy, top + minHeight))
        box = Qt.rect(left, top, right - left, bottom - top)
    }

    function nudge(dx, dy, resize) {
        const limit = (value, low, high) => Math.max(low, Math.min(value, high))
        box = resize
            ? Qt.rect(box.x, box.y, limit(box.width + dx, box.width < minimumSize ? 1 : minimumSize, width - box.x),
                      limit(box.height + dy, box.height < minimumSize ? 1 : minimumSize, height - box.y))
            : Qt.rect(limit(box.x + dx, 0, width - box.width), limit(box.y + dy, 0, height - box.height),
                      box.width, box.height)
    }

    Shortcut {
        sequence: "Escape"
        onActivated: selector.cancelled()
    }
    Shortcut {
        sequences: ["Return", "Enter"]
        onActivated: selector.confirm()
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 40
        color: "white"
        font.pixelSize: 22
        text: qsTr("Drag the frame or its handles, or draw a new one around the slide preview.\nArrow keys move it, with Shift they resize it, with Ctrl in larger steps.\nWith the pointer on an edge or corner they move that edge.\nEnter or double click applies, right click or Escape cancels.")
        horizontalAlignment: Text.AlignHCenter
    }

    Rectangle {
        visible: selector.hasBox
        x: selector.box.x
        y: selector.box.y
        width: selector.box.width
        height: selector.box.height
        color: "#303daee9"
        border { color: "#3daee9"; width: 2 }

        // the edges the arrow keys move
        Rectangle { visible: selector.edges.includes("l"); width: 4; height: parent.height; color: "#ff9500" }
        Rectangle { visible: selector.edges.includes("r"); x: parent.width - width; width: 4; height: parent.height; color: "#ff9500" }
        Rectangle { visible: selector.edges.includes("t"); width: parent.width; height: 4; color: "#ff9500" }
        Rectangle { visible: selector.edges.includes("b"); y: parent.height - height; width: parent.width; height: 4; color: "#ff9500" }

        Repeater { // handles at the corners and in the middle of the edges
            model: [[0, 0], [0.5, 0], [1, 0], [0, 0.5], [1, 0.5], [0, 1], [0.5, 1], [1, 1]]
            Rectangle {
                required property var modelData
                x: modelData[0] * parent.width - width / 2
                y: modelData[1] * parent.height - height / 2
                width: 12; height: 12
                color: "white"
                border { color: "#3daee9"; width: 2 }
            }
        }
    }

    MouseArea {
        id: area
        property string action: "" // while dragging
        property point start
        property rect origin

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        cursorShape: selector.cursorFor(action || selector.actionAt(mouseX, mouseY))

        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) { selector.cancelled(); return }
            action = selector.actionAt(mouse.x, mouse.y)
            start = Qt.point(mouse.x, mouse.y)
            origin = selector.box
        }
        onEntered: selector.selectEdges(mouseX, mouseY)
        onExited: selector.edges = ""
        onPositionChanged: (mouse) => {
            if (action === "") {
                selector.selectEdges(mouse.x, mouse.y)
                return
            }
            const x = Math.max(0, Math.min(mouse.x, selector.width))
            const y = Math.max(0, Math.min(mouse.y, selector.height))
            const dx = x - start.x, dy = y - start.y
            if (action === "draw") {
                // A click or a tiny drag is no new area: the one shown stays.
                if (Math.abs(dx) < selector.minimumSize || Math.abs(dy) < selector.minimumSize) return
                selector.started()
                selector.box = Qt.rect(Math.min(start.x, x), Math.min(start.y, y), Math.abs(dx), Math.abs(dy))
            } else if (action === "move") {
                selector.box = Qt.rect(
                    Math.max(0, Math.min(origin.x + dx, selector.width - origin.width)),
                    Math.max(0, Math.min(origin.y + dy, selector.height - origin.height)),
                    origin.width, origin.height)
            } else {
                selector.moveEdges(action, origin, dx, dy)
            }
        }
        onReleased: {
            action = ""
            selector.selectEdges(mouseX, mouseY)
        }
        onDoubleClicked: (mouse) => {
            if (mouse.button === Qt.LeftButton && selector.actionAt(mouse.x, mouse.y) !== "draw") {
                selector.confirm()
            }
        }
    }

    // Below the area, or above it at the bottom of the screen.
    Rectangle {
        visible: selector.hasBox && area.action === ""
        x: Math.max(0, Math.min(selector.box.x + selector.box.width / 2 - width / 2, selector.width - width))
        y: selector.box.y + selector.box.height + 16 + height <= selector.height
            ? selector.box.y + selector.box.height + 16 : Math.max(0, selector.box.y - height - 16)
        width: doneLabel.implicitWidth + 48
        height: doneLabel.implicitHeight + 16
        radius: height / 2
        color: doneArea.containsMouse ? "#3daee9" : "#d0202020"

        Text {
            id: doneLabel
            anchors.centerIn: parent
            text: qsTr("Done")
            color: "white"
            font.pixelSize: 18
        }
        MouseArea {
            id: doneArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: selector.confirm()
        }
    }
}
