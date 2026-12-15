// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter - See LICENSE.md and README.md
import QtQuick
import QtQuick.Shapes

// Everything the highlighter has drawn, of one kind (lines or notes), also as the copy on the
// presentation screen. Used by the highlighter windows and by the magnifier, which does not see
// them: the screen stream leaves out the windows of the application.
// The transparency applies to the layer as a whole: crossing lines do not get darker.
Item {
    id: layerRoot
    // Provides screenOrigin, mirrored, preview, mirrorScale, width and height (and for the draft
    // of a note: notePos and sizeScale()).
    required property var host
    property bool notes: false
    property bool drafts: true // the note that is being typed
    anchors.fill: parent
    layer.enabled: true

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
                required property real sizeScale
                visible: (note !== "") === strokes.notes

                Shape {
                    visible: element.note === ""
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: element.strokeColor
                        strokeWidth: element.strokeWidth * element.sizeScale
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
                    scale: element.sizeScale
                    transformOrigin: Item.TopLeft
                }
            }
        }
        Note {
            visible: layerRoot.drafts && strokes.notes && HighlighterStrokes.noting
            x: layerRoot.host.notePos.x
            y: layerRoot.host.notePos.y
            // The bar marks the end of the text.
            text: HighlighterStrokes.draft + "|"
            textColor: Settings.highlighterTextColor
            textSize: Settings.highlighterTextSize
            boxColor: Settings.highlighterTextBackground
            lineColor: Settings.highlighterTextBorder
            lineWidth: Settings.highlighterTextBorderWidth
            scale: layerRoot.host.sizeScale(HighlighterStrokes.pointer)
            transformOrigin: Item.TopLeft
        }
    }

    Strokes {
        notes: layerRoot.notes
        x: -layerRoot.host.screenOrigin.x
        y: -layerRoot.host.screenOrigin.y
    }

    Item {
        visible: layerRoot.host.mirrored
        x: (layerRoot.host.width - width) / 2
        y: (layerRoot.host.height - height) / 2
        width: layerRoot.host.preview.width * layerRoot.host.mirrorScale
        height: layerRoot.host.preview.height * layerRoot.host.mirrorScale
        clip: true
        Strokes {
            notes: layerRoot.notes
            transform: [
                Translate { x: -layerRoot.host.preview.x; y: -layerRoot.host.preview.y },
                Scale { xScale: layerRoot.host.mirrorScale; yScale: layerRoot.host.mirrorScale }
            ]
        }
    }
}
