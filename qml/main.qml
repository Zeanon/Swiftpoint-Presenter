// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter - See LICENSE.md and README.md
import QtQuick
import QtQuick.Effects
import QtQuick.Window
import org.kde.pipewire as KPipeWire

import SwiftpointPresenter.Utils 1.0 as Utils

Window {
    id: mainWindow
    property var screenId: -1
    property string screenName
    readonly property point screenOrigin: screen ? Qt.point(screen.virtualX, screen.virtualY) : Qt.point(0, 0)
    readonly property bool spotOnCurrentWindow: PresenterApp.currentSpotScreen === screenId
    // Presentation mode: this window shows the spot at the position that corresponds to the
    // pointer position in the preview area (e.g. the slide in the presenter view).
    readonly property rect preview: Settings.mirrorSourceRect
    // The spot is kept in the preview area, if the pointer area is set.
    readonly property rect pointerArea: PresenterApp.pointerArea
    readonly property bool limited: pointerArea.width > 0 && pointerArea.height > 0
    function limit(value, first, size) {
        return Math.max(first, Math.min(value, first + size - 1))
    }
    readonly property point cursor: limited
        ? Qt.point(limit(PresenterApp.currentCursorPos.x, pointerArea.x, pointerArea.width),
                   limit(PresenterApp.currentCursorPos.y, pointerArea.y, pointerArea.height))
        : PresenterApp.currentCursorPos
    readonly property bool mirrored: Settings.mirrorEnabled && !spotOnCurrentWindow
        && screenName === Settings.mirrorTargetScreen && preview.width > 0 && preview.height > 0
        && cursor.x >= preview.x && cursor.x < preview.x + preview.width
        && cursor.y >= preview.y && cursor.y < preview.y + preview.height
    // The preview shows the whole slide: map it to the largest centered area of this screen with
    // the same aspect ratio (the slide may be letterboxed on the presentation screen).
    readonly property real mirrorScale: mirrored
        ? Math.min(width / preview.width, height / preview.height) : 1.0
    readonly property real mirrorX: (width - preview.width * mirrorScale) / 2
        + (cursor.x - preview.x) * mirrorScale
    readonly property real mirrorY: (height - preview.height * mirrorScale) / 2
        + (cursor.y - preview.y) * mirrorScale
    // Spot, magnifier and laser pointer have their configured size on the presentation screen.
    // Over the preview they are scaled down, to be as large in relation to the slide as there.
    // The presentation screen, while the pointer of this window is over the preview:
    readonly property var previewTarget: {
        if (!Settings.mirrorEnabled || !spotOnCurrentWindow || screenName === Settings.mirrorTargetScreen
            || preview.width <= 0 || preview.height <= 0
            || cursor.x < preview.x || cursor.x >= preview.x + preview.width
            || cursor.y < preview.y || cursor.y >= preview.y + preview.height) {
            return null
        }
        return Qt.application.screens.find(s => s.name === Settings.mirrorTargetScreen) || null
    }
    readonly property real previewScale: previewTarget
        ? 1.0 / Math.min(previewTarget.width / preview.width, previewTarget.height / preview.height)
        : 1.0
    readonly property real dotSize: Settings.dotSize * previewScale
    // The size of the spot is relative to the screen height.
    readonly property real spotDiameter: {
        const screenHeight = previewTarget ? previewTarget.height : height
        const size = Math.max(50, Math.min(screenHeight / 100.0 * Settings.spotSize, screenHeight))
        return size * previewScale
    }

    property alias desktopPixmap: desktopImage.pixmap
    property var desktopStream: null

    width: 300; height: 200

    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus

    color: "transparent"

    readonly property double diagonal: Math.sqrt(Math.pow(Math.max(width, height),2)*2)
    readonly property real deviceScale: screen ? screen.devicePixelRatio : 1.0

    function snapToDevicePixel(value) {
        return Math.round(value * deviceScale) / deviceScale
    }

    Item {
        id: rotationItem
        anchors.centerIn: parent
        width: rotation === 0 ? mainWindow.width : mainWindow.diagonal;
        height: rotation === 0 ? mainWindow.height : width
        rotation: Settings.spotRotationAllowed ? Settings.spotRotation : 0

        // Shade and zoom end a bit inside of a border. Their edge would otherwise lie on top of
        // the antialiased edge of the border and show as light pixels around it.
        readonly property Item spotMask: Settings.showBorder && Settings.borderSize > 0
            ? spotInsetMask : spotShapeLoader

        // In presentation mode without multi-screen overlay the other screens stay empty.
        opacity: PresenterApp.overlayVisible
            && (!Settings.mirrorEnabled || Settings.multiScreenOverlayEnabled
                || mainWindow.spotOnCurrentWindow || mainWindow.mirrored) ? 1.0 : 0.0

        Item {
            id: desktopItem
            anchors.centerIn: centerRect
            visible: false; enabled: false; clip: true
            scale: Settings.zoomFactor
            width: centerRect.width / scale; height: centerRect.height / scale

            Item {
                id: desktopSource
                rotation: -rotationItem.rotation
                readonly property real xOffset: Math.floor(parent.width/2.0 + ((rotationItem.width-mainWindow.width)/2))
                readonly property real yOffset: Math.floor(parent.height/2.0 + ((rotationItem.height-mainWindow.height)/2))
                readonly property real rawX: -ma.posX + xOffset
                readonly property real rawY: -ma.posY + yOffset
                readonly property real sampleScaleX: desktopTexture.textureSize.width / parent.width
                readonly property real sampleScaleY: desktopTexture.textureSize.height / parent.height
                x: rotation == 0 ? Math.round(rawX * sampleScaleX) / sampleScaleX : rawX
                y: rotation == 0 ? Math.round(rawY * sampleScaleY) / sampleScaleY : rawY
                width: mainWindow.width; height: mainWindow.height

                Utils.Image {
                    id: desktopImage
                    anchors.fill: parent
                    smooth: desktopSource.rotation != 0 || mainWindow.deviceScale != 1.0
                    visible: !desktopStreamItem.ready
                }

                ShaderEffectSource {
                    anchors.fill: parent
                    sourceItem: desktopStreamItem
                    sourceRect: Qt.rect(0, 0,
                                        desktopStreamItem.width,
                                        desktopStreamItem.height)
                    live: true
                    smooth: true
                    visible: desktopStreamItem.ready
                }
            }
        }

        KPipeWire.PipeWireSourceItem {
            id: desktopStreamItem
            visible: mainWindow.visible
            enabled: false
            width: mainWindow.width
            height: mainWindow.height
            nodeId: mainWindow.desktopStream
                    ? mainWindow.desktopStream.nodeId : 0
            allowDmaBuf: true
        }

        ShaderEffectSource {
            id: desktopTexture
            readonly property bool useDirectStream: desktopStreamItem.ready
            anchors.fill: centerRect
            visible: false
            sourceItem: useDirectStream ? desktopStreamItem : desktopItem
            hideSource: useDirectStream
            sourceRect: useDirectStream
                ? Qt.rect(
                    mainWindow.snapToDevicePixel(
                        centerRect.x + centerRect.width / 2 - desktopItem.width / 2),
                    mainWindow.snapToDevicePixel(
                        centerRect.y + centerRect.height / 2 - desktopItem.height / 2),
                    desktopItem.width,
                    desktopItem.height)
                : Qt.rect(0, 0, desktopItem.width, desktopItem.height)
            smooth: Settings.zoomMode !== "pixel"
            textureSize: Qt.size(
                Math.max(1, Math.round(desktopItem.width * mainWindow.deviceScale)),
                Math.max(1, Math.round(desktopItem.height * mainWindow.deviceScale)))
        }

        ShaderEffect {
            id: textZoom
            anchors.fill: centerRect
            visible: false
            property variant source: desktopTexture
            property size outputSize: Qt.size(
                Math.max(1, Math.round(width * mainWindow.deviceScale)),
                Math.max(1, Math.round(height * mainWindow.deviceScale)))
            fragmentShader: "qrc:/shaders/textzoom.frag.qsb"
        }

        MultiEffect {
            visible: Settings.zoomEnabled && (mainWindow.spotOnCurrentWindow || mainWindow.mirrored)
            anchors.fill: centerRect
            source: Settings.zoomMode === "text" ? textZoom : desktopTexture
            maskEnabled: true
            maskSource: rotationItem.spotMask
            maskThresholdMin: 0.5; maskSpreadAtMin: 1.0 // antialiased edge
            enabled: false
        }

        // What the highlighter has drawn: the screen stream leaves out the windows of the
        // application, so the magnifier would not show it. Drawn again, magnified like the screen.
        QtObject {
            id: strokeHost
            readonly property point screenOrigin: mainWindow.screenOrigin
            readonly property rect preview: Settings.mirrorSourceRect
            readonly property real width: mainWindow.width
            readonly property real height: mainWindow.height
            readonly property bool mirrored: Settings.mirrorEnabled
                && mainWindow.screenName === Settings.mirrorTargetScreen
                && preview.width > 0 && preview.height > 0
            readonly property real mirrorScale: mirrored
                ? Math.min(width / preview.width, height / preview.height) : 1.0
            // Not used: the note that is being typed is not shown here.
            readonly property point notePos: Qt.point(0, 0)
            function sizeScale(pos) { return 1.0 }
        }
        // Only with a magnifier: otherwise the layers would be set up and drawn with every
        // overlay for nothing (and show up as a flicker when the overlay appears). They stay
        // while the magnifier is on, so that they are not built again with every overlay.
        Loader {
            anchors.fill: centerRect
            active: Settings.zoomEnabled
            sourceComponent: Item {
                Item {
                    id: strokeScene
                    enabled: false // drawn only through the texture below
                    anchors.fill: parent
                    clip: true
                    Item {
                        anchors.fill: parent
                        rotation: -rotationItem.rotation // upright like the desktop
                        Item {
                            x: centerRect.width / 2 - ma.posX * Settings.zoomFactor
                            y: centerRect.height / 2 - ma.posY * Settings.zoomFactor
                            width: mainWindow.width; height: mainWindow.height
                            scale: Settings.zoomFactor
                            transformOrigin: Item.TopLeft
                            HighlighterLayer { host: strokeHost; drafts: false; opacity: Settings.highlighterOpacity }
                            HighlighterLayer { host: strokeHost; drafts: false; notes: true; opacity: Settings.highlighterTextOpacity }
                        }
                    }
                }
                ShaderEffectSource {
                    id: strokeTexture
                    anchors.fill: parent
                    visible: false
                    sourceItem: strokeScene
                    hideSource: true
                    live: mainWindow.spotOnCurrentWindow || mainWindow.mirrored
                }
                MultiEffect {
                    visible: mainWindow.spotOnCurrentWindow || mainWindow.mirrored
                    anchors.fill: parent
                    source: strokeTexture
                    maskEnabled: true
                    maskSource: rotationItem.spotMask
                    maskThresholdMin: 0.5; maskSpreadAtMin: 1.0
                    enabled: false
                }
            }
        }

        Item {
            anchors.fill: parent
            MouseArea {
                id: ma

                readonly property bool calculateMapping: (Settings.multiScreenOverlayEnabled || Settings.mirrorEnabled)
                    && !mainWindow.spotOnCurrentWindow
                readonly property point globalPos: calculateMapping ? mainWindow.cursor : Qt.point(0,0)
                readonly property point mappedPos: calculateMapping ? mainWindow.contentItem.mapFromGlobal(globalPos.x, globalPos.y) : globalPos
                // Position of the pointer area in this window, if it is on this screen
                readonly property point areaPos: mainWindow.limited
                    ? mainWindow.contentItem.mapFromGlobal(mainWindow.pointerArea.x, mainWindow.pointerArea.y)
                    : Qt.point(0,0)
                readonly property bool areaHere: mainWindow.limited
                    && areaPos.x >= 0 && areaPos.x < mainWindow.width
                    && areaPos.y >= 0 && areaPos.y < mainWindow.height
                // Exact position, for the laser pointer: rounded differently on the two screens
                // it would not hit the same place of the slide.
                readonly property real exactX: spotOnCurrentWindow
                    ? (areaHere ? mainWindow.limit(mouseX, areaPos.x, mainWindow.pointerArea.width) : mouseX)
                    : (mainWindow.mirrored ? mainWindow.mirrorX : mappedPos.x)
                readonly property real exactY: spotOnCurrentWindow
                    ? (areaHere ? mainWindow.limit(mouseY, areaPos.y, mainWindow.pointerArea.height) : mouseY)
                    : (mainWindow.mirrored ? mainWindow.mirrorY : mappedPos.y)
                // Whole pixels for spot and zoom
                readonly property int posX: exactX
                readonly property int posY: exactY

                // A normal cursor as soon as the overlay ends: the window is still there for a moment,
                // and a cursor it left blank would stay hidden.
                cursorShape: PresenterApp.overlayVisible ? Settings.cursor : Qt.ArrowCursor
                anchors.fill: parent
                hoverEnabled: true
                onClicked: { PresenterApp.spotlightWindowClicked() }
                onExited: { PresenterApp.cursorExitedWindow() }
                onEntered: { PresenterApp.cursorEntered(screenId) }
                onPositionChanged: (mouse) => {

                    if (Settings.multiScreenOverlayEnabled || Settings.mirrorEnabled) {
                        PresenterApp.cursorPositionChanged(
                            mainWindow.contentItem.mapToGlobal(mouse.x, mouse.y))
                    }
                }
            }
        }

        Rectangle {
            id: centerRect
            opacity: Settings.shadeOpacity
            height: Math.floor(mainWindow.spotDiameter)
            width: height
            x: mainWindow.snapToDevicePixel(ma.posX - width/2)
            y: mainWindow.snapToDevicePixel(ma.posY - height/2)
            color: Settings.shadeColor
            visible: false
            enabled: false
        }

        Loader {
            id: spotShapeLoader
            visible: false; enabled: false
            anchors.centerIn: centerRect
            width: centerRect.width;  height: width
            layer.enabled: true
            sourceComponent: Qt.createComponent(Settings.spotShape)
            onLoaded: item.visible = true
        }

        Item {
            id: spotInsetMask
            anchors.centerIn: centerRect
            width: centerRect.width;  height: width
            enabled: false; visible: false
            layer.enabled: true
            Item {
                id: spotShapeInset
                anchors.centerIn: parent
                width: parent.width; height: width
                // 1.5 pixels, but not more than the width of the border
                scale: width > 0 ? 1.0 - Math.min(3.0 / width, Settings.borderSize / 100.0) : 1.0
                property Component component: spotShapeLoader.sourceComponent
                property QtObject innerObject
                onComponentChanged: {
                    if (innerObject) innerObject.destroy()
                    innerObject = component.createObject(spotShapeInset, {visible: true})
                }
            }
        }

        MultiEffect {
            id: spot
            visible: Settings.showSpotShade
            opacity: centerRect.opacity
            anchors.fill: centerRect
            source: centerRect
            maskEnabled: true
            maskInverted: true
            maskSource: rotationItem.spotMask
            maskThresholdMin: 0.5; maskSpreadAtMin: 1.0 // antialiased edge
            enabled: false
        }

        Loader {
            id: borderShapeLoader
            anchors.centerIn: centerRect
            width: centerRect.width;  height: width
            visible: false; enabled: false
            layer.enabled: true
            sourceComponent: spotShapeLoader.sourceComponent
            onLoaded: {
                item.visible = true
                item.color = Qt.binding(function(){ return Settings.borderColor; })
            }
        }

        Item {
            id: borderShapeMask
            anchors.centerIn: centerRect
            width: centerRect.width;  height: width
            enabled: false; visible: false
            layer.enabled: true
            Item {
                id: borderShapeScaled
                anchors.centerIn: parent
                width: parent.width; height: width
                scale: (100 - Settings.borderSize) * 1.0 / 100.0
                property Component component: borderShapeLoader.sourceComponent
                property QtObject innerObject
                onComponentChanged: {
                    if (innerObject) innerObject.destroy()
                    innerObject = component.createObject(borderShapeScaled, {visible: true})
                }
            }
        }

        MultiEffect {
            id: spotBorder
            visible: Settings.showBorder && Settings.borderSize > 0
            opacity: Settings.borderOpacity
            anchors.fill: centerRect
            source: borderShapeLoader
            maskEnabled: true
            maskInverted: true
            maskSource: borderShapeMask
            maskThresholdMin: 0.5; maskSpreadAtMin: 1.0 // antialiased edge
            enabled: false
        }

        Item {
            id: dotTrailHistory
            readonly property real currentX: ma.exactX
            readonly property real currentY: ma.exactY
            property real point1X: currentX
            property real point1Y: currentY
            property real point2X: currentX
            property real point2Y: currentY
            property real point3X: currentX
            property real point3Y: currentY
            property real point4X: currentX
            property real point4Y: currentY
            property real point5X: currentX
            property real point5Y: currentY
            property real point6X: currentX
            property real point6Y: currentY

            function reset() {
                point1X = currentX; point1Y = currentY
                point2X = currentX; point2Y = currentY
                point3X = currentX; point3Y = currentY
                point4X = currentX; point4Y = currentY
                point5X = currentX; point5Y = currentY
                point6X = currentX; point6Y = currentY
            }

            Timer {
                interval: 24
                repeat: true
                running: mainWindow.visible && PresenterApp.overlayVisible
                         && Settings.showCenterDot && Settings.dotTrailEnabled
                onRunningChanged: if (running) dotTrailHistory.reset()
                onTriggered: {
                    const dx = dotTrailHistory.currentX - dotTrailHistory.point1X
                    const dy = dotTrailHistory.currentY - dotTrailHistory.point1Y
                    const jump = 300 * mainWindow.mirrorScale
                    if (dx * dx + dy * dy > jump * jump) {
                        dotTrailHistory.reset()
                        return
                    }
                    dotTrailHistory.point6X = dotTrailHistory.point5X
                    dotTrailHistory.point6Y = dotTrailHistory.point5Y
                    dotTrailHistory.point5X = dotTrailHistory.point4X
                    dotTrailHistory.point5Y = dotTrailHistory.point4Y
                    dotTrailHistory.point4X = dotTrailHistory.point3X
                    dotTrailHistory.point4Y = dotTrailHistory.point3Y
                    dotTrailHistory.point3X = dotTrailHistory.point2X
                    dotTrailHistory.point3Y = dotTrailHistory.point2Y
                    dotTrailHistory.point2X = dotTrailHistory.point1X
                    dotTrailHistory.point2Y = dotTrailHistory.point1Y
                    dotTrailHistory.point1X = dotTrailHistory.currentX
                    dotTrailHistory.point1Y = dotTrailHistory.currentY
                }
            }
        }

        ShaderEffect {
            id: dotTrail
            // The curve may leave the box around the samples by a part of their distance.
            readonly property real margin: Math.max(4, mainWindow.dotSize)
                + Math.max(maximumX - minimumX, maximumY - minimumY) / 4
            readonly property real minimumX: Math.min(dotTrailHistory.currentX, dotTrailHistory.point1X,
                dotTrailHistory.point2X, dotTrailHistory.point3X, dotTrailHistory.point4X,
                dotTrailHistory.point5X, dotTrailHistory.point6X)
            readonly property real maximumX: Math.max(dotTrailHistory.currentX, dotTrailHistory.point1X,
                dotTrailHistory.point2X, dotTrailHistory.point3X, dotTrailHistory.point4X,
                dotTrailHistory.point5X, dotTrailHistory.point6X)
            readonly property real minimumY: Math.min(dotTrailHistory.currentY, dotTrailHistory.point1Y,
                dotTrailHistory.point2Y, dotTrailHistory.point3Y, dotTrailHistory.point4Y,
                dotTrailHistory.point5Y, dotTrailHistory.point6Y)
            readonly property real maximumY: Math.max(dotTrailHistory.currentY, dotTrailHistory.point1Y,
                dotTrailHistory.point2Y, dotTrailHistory.point3Y, dotTrailHistory.point4Y,
                dotTrailHistory.point5Y, dotTrailHistory.point6Y)

            x: minimumX - margin; y: minimumY - margin
            width: Math.max(1, maximumX - minimumX + margin * 2)
            height: Math.max(1, maximumY - minimumY + margin * 2)
            z: 1
            visible: Settings.showCenterDot && Settings.dotTrailEnabled
            opacity: Settings.dotOpacity
            property size outputSize: Qt.size(width, height)
            property real dotSize: mainWindow.dotSize
            property color dotColor: Settings.dotColor
            property point point0: Qt.point(dotTrailHistory.currentX - x, dotTrailHistory.currentY - y)
            property point point1: Qt.point(dotTrailHistory.point1X - x, dotTrailHistory.point1Y - y)
            property point point2: Qt.point(dotTrailHistory.point2X - x, dotTrailHistory.point2Y - y)
            property point point3: Qt.point(dotTrailHistory.point3X - x, dotTrailHistory.point3Y - y)
            property point point4: Qt.point(dotTrailHistory.point4X - x, dotTrailHistory.point4Y - y)
            property point point5: Qt.point(dotTrailHistory.point5X - x, dotTrailHistory.point5Y - y)
            property point point6: Qt.point(dotTrailHistory.point6X - x, dotTrailHistory.point6Y - y)
            fragmentShader: "qrc:/shaders/dottrail.frag.qsb"
        }

        // Motion blur: a fast dot jumps from frame to frame and is seen in several places at once.
        // A streak back to where it was in the last frame joins them.
        Rectangle {
            id: dotBlur
            property point last: Qt.point(0, 0)  // position in the latest frame
            property point start: Qt.point(0, 0) // and in the one before
            readonly property real dx: ma.exactX - start.x
            readonly property real dy: ma.exactY - start.y
            readonly property real distance: Math.sqrt(dx * dx + dy * dy)

            // From the center of one dot to the center of the other, with round ends.
            x: start.x - height / 2
            y: start.y - height / 2
            width: distance + height
            height: mainWindow.dotSize
            radius: height / 2
            antialiasing: true
            transformOrigin: Item.Left
            transform: Rotation {
                origin.x: dotBlur.height / 2; origin.y: dotBlur.height / 2
                angle: Math.atan2(dotBlur.dy, dotBlur.dx) * 180 / Math.PI
            }
            color: Settings.dotColor
            opacity: Settings.dotOpacity * 0.7
            z: 1
            // Not for a jump to another place, e.g. into or out of the preview.
            visible: blurFrames.running && distance > 1 && distance < 300 * mainWindow.mirrorScale

            // Frames are only followed while the dot moves: they would redraw the overlay all the time.
            readonly property bool wanted: mainWindow.visible && PresenterApp.overlayVisible
                                           && Settings.showCenterDot && Settings.dotMotionBlur
            readonly property point target: Qt.point(ma.exactX, ma.exactY)
            property bool resting: true
            onTargetChanged: resting = false
            onWantedChanged: if (wanted) {
                last = target
                start = target
                resting = true
            }

            FrameAnimation {
                id: blurFrames
                running: dotBlur.wanted && !dotBlur.resting
                onTriggered: {
                    dotBlur.start = dotBlur.last
                    dotBlur.last = dotBlur.target
                    dotBlur.resting = dotBlur.start.x === dotBlur.last.x && dotBlur.start.y === dotBlur.last.y
                }
            }
        }

        Rectangle {
            id: solidDotCursor
            antialiasing: true
            x: ma.exactX - width / 2
            y: ma.exactY - height / 2
            width: mainWindow.dotSize; height: width
            radius: width * 0.5
            color: Settings.dotColor
            z: 2
            visible: Settings.showCenterDot && Settings.dotMode === "solid"
            opacity: Settings.dotOpacity
            enabled: false
        }

        ShaderEffect {
            id: diffuseDotCursor
            x: ma.exactX - width / 2
            y: ma.exactY - height / 2
            width: Math.max(24, mainWindow.dotSize * 5)
            height: width
            z: 2
            visible: Settings.showCenterDot && Settings.dotMode === "diffuse"
            opacity: Settings.dotOpacity
            property size outputSize: Qt.size(width, height)
            property real dotSize: mainWindow.dotSize
            property color dotColor: Settings.dotColor
            property real time: 0
            fragmentShader: "qrc:/shaders/diffusedot.frag.qsb"

            NumberAnimation on time {
                from: 0; to: 100
                duration: 100000
                loops: Animation.Infinite
                running: diffuseDotCursor.visible && PresenterApp.overlayVisible
            }
        }

        Rectangle {
            id: topRect
            visible: spot.visible
            color: centerRect.color
            opacity: centerRect.opacity
            anchors{ top: parent.top; bottom: centerRect.top; left: parent.left; right: parent.right }
            enabled: false
        }

        Rectangle {
            id: bottomRect
            visible: spot.visible
            color: centerRect.color
            opacity: centerRect.opacity
            anchors{ top: centerRect.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
            enabled: false
        }

        Rectangle {
            id: leftRect
            visible: spot.visible
            color: centerRect.color
            opacity: centerRect.opacity
            anchors{ top: topRect.bottom; bottom: bottomRect.top; left: parent.left; right: centerRect.left }
            enabled: false
        }

        Rectangle {
            id: rightRect
            visible: spot.visible
            color: centerRect.color
            opacity: centerRect.opacity
            anchors{ top: topRect.bottom; bottom: bottomRect.top; left: centerRect.right; right: parent.right }
            enabled: false
        }
    }
} // Window
