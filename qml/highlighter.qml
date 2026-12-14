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

    // The note being typed appears next to the pointer.
    readonly property point notePos: Qt.point(HighlighterStrokes.pointer.x + 16,
                                              HighlighterStrokes.pointer.y + 16)

    // A box with round corners around the text, if its colors are not transparent.
    component Note: Rectangle {
        id: box
        property alias text: label.text
        property alias textColor: label.color
        property int textSize: 1
        property color boxColor: "transparent"
        property color lineColor: "transparent"
        property int lineWidth: 0 // 0: follows the text size
        readonly property int autoLineWidth: Math.max(2, Math.round(textSize / 14))
        // A wider border moves the text further in.
        readonly property int padding: boxColor.a > 0 || lineColor.a > 0
                                       ? Math.round(textSize * 0.4)
                                         + Math.max(0, border.width - autoLineWidth) : 0

        width: label.implicitWidth + 2 * padding
        height: label.implicitHeight + 2 * padding
        radius: textSize * 0.35
        color: boxColor
        border.color: lineColor
        border.width: lineColor.a <= 0 ? 0
                      : lineWidth > 0 ? lineWidth : autoLineWidth

        Text {
            id: label
            x: box.padding
            y: box.padding
            textFormat: Text.PlainText
            font.pixelSize: box.textSize
            // Readable on any screen content without a background.
            style: box.boxColor.a > 0 ? Text.Normal : Text.Outline
            styleColor: "#000000"
        }
    }

    // The lines, or the text notes.
    component Strokes: Item {
        id: strokes
        property bool notes: false
        Repeater {
            model: HighlighterStrokes
            Item {
                id: element
                required property var points
                required property color strokeColor
                required property int strokeWidth
                required property string note
                required property color boxColor
                required property color lineColor
                required property int lineWidth
                visible: (note !== "") === strokes.notes

                Shape {
                    visible: element.note === ""
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: element.strokeColor
                        strokeWidth: element.strokeWidth
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathPolyline { path: element.note === "" ? element.points : [] }
                    }
                }
                Note {
                    visible: element.note !== ""
                    x: element.points[0].x
                    y: element.points[0].y
                    text: element.note
                    textColor: element.strokeColor
                    textSize: element.note !== "" ? element.strokeWidth : 1
                    boxColor: element.note !== "" ? element.boxColor : "transparent"
                    lineColor: element.note !== "" ? element.lineColor : "transparent"
                    lineWidth: element.lineWidth
                }
            }
        }
        Note {
            visible: strokes.notes && HighlighterStrokes.noting
            x: window.notePos.x
            y: window.notePos.y
            // The bar marks the end of the text.
            text: HighlighterStrokes.draft + "|"
            textColor: Settings.highlighterTextColor
            textSize: Settings.highlighterTextSize
            boxColor: Settings.highlighterTextBackground
            lineColor: Settings.highlighterTextBorder
            lineWidth: Settings.highlighterTextBorderWidth
        }
    }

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

    // Everything of one kind, also as the copy on the presentation screen. The transparency
    // applies to the layer as a whole: crossing lines do not get darker.
    component Layer: Item {
        id: layerItem
        property bool notes: false
        anchors.fill: parent
        layer.enabled: true

        Strokes {
            notes: layerItem.notes
            x: -window.screenOrigin.x
            y: -window.screenOrigin.y
        }

        Item {
            visible: window.mirrored
            x: (window.width - width) / 2
            y: (window.height - height) / 2
            width: window.preview.width * window.mirrorScale
            height: window.preview.height * window.mirrorScale
            clip: true
            Strokes {
                notes: layerItem.notes
                transform: [
                    Translate { x: -window.preview.x; y: -window.preview.y },
                    Scale { xScale: window.mirrorScale; yScale: window.mirrorScale }
                ]
            }
        }
    }

    Layer { opacity: Settings.highlighterOpacity }
    Layer { notes: true; opacity: Settings.highlighterTextOpacity }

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
            HighlighterStrokes.erase(globalPos(mouse), Math.max(12, Settings.highlighterWidth))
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
                                                 Settings.highlighterTextBorderWidth)
                }
            } else if (mouse.button === Qt.RightButton) {
                HighlighterStrokes.end()
                erase(mouse)
            } else {
                HighlighterStrokes.begin(globalPos(mouse), Settings.highlighterColor, Settings.highlighterWidth)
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
        anchors.horizontalCenter: parent.horizontalCenter
        y: 16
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
