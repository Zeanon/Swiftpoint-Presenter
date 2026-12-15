// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter - See LICENSE.md and README.md
import QtQuick
import QtQuick.Shapes

// One window per screen, only while the highlighter is on. Dragging with the left button draws,
// with the right button erases. A text note follows the pointer while it is typed; a left click
// places it.
Window {
    id: window
    property point screenOrigin
    property string screenName
    property bool active: true
    property bool exitButton: false

    flags: Qt.FramelessWindowHint
    color: "transparent"

    // Presentation mode: what is drawn over the slide preview also appears on the presentation
    // screen, at the same place of the slide.
    readonly property rect preview: Settings.mirrorSourceRect
    readonly property bool mirrored: Settings.mirrorEnabled && screenName === Settings.mirrorTargetScreen
        && preview.width > 0 && preview.height > 0
    readonly property real mirrorScale: mirrored
        ? Math.min(width / preview.width, height / preview.height) : 1.0

    // As the spot, strokes and notes have their configured size on the presentation screen: over
    // the preview they are scaled down, to be as large in relation to the slide as there.
    function sizeScale(pos) {
        if (!Settings.mirrorEnabled || preview.width <= 0 || preview.height <= 0
            || pos.x < preview.x || pos.x >= preview.x + preview.width
            || pos.y < preview.y || pos.y >= preview.y + preview.height) {
            return 1.0
        }
        const target = Qt.application.screens.find(s => s.name === Settings.mirrorTargetScreen)
        // Not on the presentation screen itself.
        if (!target || (pos.x >= target.virtualX && pos.x < target.virtualX + target.width
                        && pos.y >= target.virtualY && pos.y < target.virtualY + target.height)) {
            return 1.0
        }
        return 1.0 / Math.min(target.width / preview.width, target.height / preview.height)
    }

    // The note being typed appears next to the pointer.
    readonly property point notePos: Qt.point(HighlighterStrokes.pointer.x + 16,
                                              HighlighterStrokes.pointer.y + 16)

    // Takes the keyboard while a note is typed; the text is shown by the layers above.
    TextEdit {
        id: editor
        opacity: 0
        textFormat: TextEdit.PlainText
        enabled: HighlighterStrokes.noting
        focus: HighlighterStrokes.noting
        property bool loading: false // the draft is read, not typed
        onTextChanged: if (HighlighterStrokes.noting && !loading) HighlighterStrokes.draft = text
        Keys.onEscapePressed: HighlighterStrokes.cancelNote()
    }
    Connections {
        target: HighlighterStrokes
        function onNotingChanged() {
            // A note that is continued after a screen change already has text.
            editor.loading = true
            editor.text = HighlighterStrokes.noting ? HighlighterStrokes.draft : ""
            editor.cursorPosition = editor.length
            editor.loading = false
            if (HighlighterStrokes.noting) editor.forceActiveFocus()
        }
    }
    // Another window of the highlighter may have typed some of the text already.
    onActiveFocusItemChanged: {
        if (HighlighterStrokes.noting && activeFocusItem === editor && editor.text !== HighlighterStrokes.draft) {
            editor.text = HighlighterStrokes.draft
            editor.cursorPosition = editor.length
        }
    }

    HighlighterLayer { host: window; opacity: Settings.highlighterOpacity }
    HighlighterLayer { host: window; notes: true; opacity: Settings.highlighterTextOpacity }

    // Shows the thickness of the line at the pointer for a moment after it was changed, e.g. by
    // the scroll wheel, also on the copy on the presentation screen.
    readonly property int lineWidth: Settings.highlighterWidth
    Connections {
        target: Settings
        function onHighlighterWidthStepped() { if (window.active) { widthMarkTimer.restart() } }
    }
    Timer { id: widthMarkTimer; interval: 1200 }
    component WidthMark: Rectangle {
        required property real diameter
        visible: widthMarkTimer.running
        width: diameter; height: diameter
        radius: diameter / 2
        color: Settings.highlighterColor
        opacity: Settings.highlighterOpacity
        border.width: 1
        border.color: "#80000000"
    }
    WidthMark {
        diameter: window.lineWidth * window.sizeScale(HighlighterStrokes.pointer)
        x: HighlighterStrokes.pointer.x - window.screenOrigin.x - diameter / 2
        y: HighlighterStrokes.pointer.y - window.screenOrigin.y - diameter / 2
    }
    WidthMark {
        readonly property real k: window.mirrorScale
        diameter: window.lineWidth * window.sizeScale(HighlighterStrokes.pointer) * k
        visible: widthMarkTimer.running && window.mirrored
                 && HighlighterStrokes.pointer.x >= window.preview.x
                 && HighlighterStrokes.pointer.x < window.preview.x + window.preview.width
                 && HighlighterStrokes.pointer.y >= window.preview.y
                 && HighlighterStrokes.pointer.y < window.preview.y + window.preview.height
        x: (window.width - window.preview.width * k) / 2
           + (HighlighterStrokes.pointer.x - window.preview.x) * k - diameter / 2
        y: (window.height - window.preview.height * k) / 2
           + (HighlighterStrokes.pointer.y - window.preview.y) * k - diameter / 2
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        cursorShape: window.active ? Qt.CrossCursor : Qt.ArrowCursor

        function globalPos(mouse) {
            return Qt.point(mouse.x + window.screenOrigin.x, mouse.y + window.screenOrigin.y)
        }
        function follow(mouse) {
            HighlighterStrokes.pointer = globalPos(mouse)
        }
        function erase(mouse) {
            HighlighterStrokes.erase(globalPos(mouse), Math.max(12, Settings.highlighterWidth)
                                                       * window.sizeScale(globalPos(mouse)))
        }

        // The scroll wheel sets the thickness of the lines.
        property real wheelRest: 0
        onWheel: (wheel) => {
            wheelRest += wheel.angleDelta.y / 120
            const steps = Math.trunc(wheelRest)
            if (steps !== 0) {
                wheelRest -= steps
                Settings.changeHighlighterWidth(steps)
            }
        }

        onEntered: HighlighterStrokes.pointer = Qt.point(mouseX + window.screenOrigin.x,
                                                        mouseY + window.screenOrigin.y)
        onPressed: (mouse) => {
            follow(mouse)
            if (HighlighterStrokes.noting) {
                if (mouse.button === Qt.RightButton) {
                    HighlighterStrokes.cancelNote()
                } else {
                    HighlighterStrokes.placeNote(window.notePos, Settings.highlighterTextColor,
                                                 Settings.highlighterTextSize,
                                                 Settings.highlighterTextBackground,
                                                 Settings.highlighterTextBorder,
                                                 Settings.highlighterTextBorderWidth,
                                                 window.sizeScale(HighlighterStrokes.pointer))
                }
            } else if (mouse.button === Qt.RightButton) {
                HighlighterStrokes.end()
                erase(mouse)
            } else {
                HighlighterStrokes.begin(globalPos(mouse), Settings.highlighterColor, Settings.highlighterWidth,
                                         window.sizeScale(globalPos(mouse)))
            }
        }
        onPositionChanged: (mouse) => {
            follow(mouse)
            // The spotlight keeps track of the pointer, for the pointer area of presentation mode.
            PresenterApp.cursorPositionChanged(globalPos(mouse))
            if (mouse.buttons & Qt.RightButton) {
                erase(mouse)
            } else if (mouse.buttons & Qt.LeftButton) {
                HighlighterStrokes.extend(globalPos(mouse))
            }
        }
        onReleased: (mouse) => { if (mouse.button === Qt.LeftButton) HighlighterStrokes.end() }
        onCanceled: HighlighterStrokes.end()
    }

    // Only if the highlighter was started from the applet. Not for the audience in presentation
    // mode, the other screen has the button.
    Rectangle {
        visible: window.exitButton && !window.mirrored && !HighlighterStrokes.noting
        // Inside the preview area while the presenter cannot leave it.
        readonly property rect area: PresenterApp.pointerArea
        readonly property point areaPos: Qt.point(area.x - window.screenOrigin.x,
                                                  area.y - window.screenOrigin.y)
        readonly property bool areaHere: area.width > 0 && areaPos.x >= 0 && areaPos.x < window.width
                                         && areaPos.y >= 0 && areaPos.y < window.height
        x: areaHere ? areaPos.x + (area.width - width) / 2 : (parent.width - width) / 2
        y: areaHere ? areaPos.y + 16 : 16
        width: exitLabel.implicitWidth + 32
        height: exitLabel.implicitHeight + 16
        radius: height / 2
        color: exitArea.containsMouse ? "#da4453" : "#d0202020"

        Text {
            id: exitLabel
            anchors.centerIn: parent
            text: "\u2715  " + HighlighterEndText
            color: "white"
            font.pixelSize: 16
        }
        MouseArea {
            id: exitArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
            onClicked: PresenterApp.endHighlighter()
        }
    }
}
