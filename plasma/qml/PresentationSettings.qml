// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

// Settings of the presentation mode, like the "Presentation" page of the preferences.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.plasmoid

ColumnLayout {
    id: root

    required property var backend
    required property PlasmoidItem plasmoidItem

    // Empty while the application is not running (or too old to know these settings).
    readonly property var settings: backend ? backend.presentation : ({})
    readonly property bool available: settings.enabled !== undefined
    property bool expanded: false
    // Only replaced if the list changes: the rows would be created again and the list
    // would scroll back to the top with every change of the settings otherwise.
    property var appNames: []

    function reloadApps() {
        const names = root.settings.apps ?? []
        if (JSON.stringify(names) === JSON.stringify(root.appNames))
            return
        const added = root.appNames.length > 0 && names.length > root.appNames.length
        root.appNames = names
        if (added) // show the new application, once the list has its new size
            Qt.callLater(() => appScroll.contentItem.contentY =
                Math.max(0, appScroll.contentHeight - appScroll.availableHeight))
    }

    function set(key, value) {
        root.backend.setPresentationSetting(key, value)
    }

    // The area as shown by the number fields, to keep input that is not complete yet.
    property string shownArea: ""

    component AreaSpinBox: PlasmaComponents3.SpinBox {
        // Only as wide as screen coordinates need it.
        Layout.preferredWidth: Kirigami.Units.gridUnit * 6
        editable: true
        // Scrolling the applet must not move the area by accident.
        wheelEnabled: false
        to: 100000
        // Without thousands separators.
        textFromValue: (value, locale) => String(value)
        valueFromText: (text, locale) => parseInt(text, 10) || 0
        onValueModified: root.storeArea()
    }

    function storeArea() {
        if (root.available && areaWidth.value > 0 && areaHeight.value > 0)
            root.set("area", [areaX.value, areaY.value, areaWidth.value, areaHeight.value].join(", "))
    }

    function reloadArea() {
        const area = root.settings.area ?? ""
        if (area === root.shownArea)
            return
        root.shownArea = area
        const values = area === "" ? [0, 0, 0, 0] : area.split(",").map(Number)
        // Only without an area width and height can be zero.
        areaWidth.from = areaHeight.from = area === "" ? 0 : 1
        areaX.value = values[0]
        areaY.value = values[1]
        areaWidth.value = values[2]
        areaHeight.value = values[3]
    }

    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing

        PlasmaComponents3.CheckBox {
            text: i18n("Presentation mode")
            font.bold: true
            enabled: root.available
            checked: root.available && root.settings.enabled
            onClicked: root.set("enabled", checked)
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }

        PlasmaComponents3.ToolButton {
            icon.name: root.expanded ? "arrow-up" : "arrow-down"
            text: root.expanded ? i18n("Hide settings") : i18n("Show settings")
            display: PlasmaComponents3.AbstractButton.IconOnly
            enabled: root.available
            onClicked: root.expanded = !root.expanded

            PlasmaComponents3.ToolTip.text: text
            PlasmaComponents3.ToolTip.visible: hovered
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        visible: root.available && root.expanded

        RowLayout {
            Layout.fillWidth: true

            PlasmaComponents3.Label {
                text: i18n("Presentation screen:")
            }

            NoWheelComboBox {
                Layout.fillWidth: true
                model: root.available ? root.settings.screenLabels : []
                currentIndex: root.available
                    ? root.settings.screens.indexOf(root.settings.targetScreen) : -1
                onActivated: (index) => root.set("targetScreen", root.settings.screens[index])
            }
        }

        RowLayout {
            Layout.fillWidth: true

            // The preview area in desktop coordinates.
            GridLayout {
                columns: 4

                PlasmaComponents3.Label { text: i18n("X:") }
                AreaSpinBox { id: areaX; from: -100000 }
                PlasmaComponents3.Label { text: i18n("Y:") }
                AreaSpinBox { id: areaY; from: -100000 }
                PlasmaComponents3.Label { text: i18n("Width:") }
                AreaSpinBox { id: areaWidth }
                PlasmaComponents3.Label { text: i18n("Height:") }
                AreaSpinBox { id: areaHeight }
            }

            PlasmaComponents3.ToolButton {
                icon.name: root.settings.frameShown ? "view-hidden" : "view-visible"
                text: root.settings.frameShown ? i18n("Hide frame") : i18n("Show frame")
                display: PlasmaComponents3.AbstractButton.IconOnly
                onClicked: root.set("frameShown", !root.settings.frameShown)

                PlasmaComponents3.ToolTip.text: text
                PlasmaComponents3.ToolTip.visible: hovered
            }

            PlasmaComponents3.ToolButton {
                icon.name: "edit-clear"
                text: i18n("Remove the preview area")
                display: PlasmaComponents3.AbstractButton.IconOnly
                enabled: root.available && root.settings.area !== ""
                onClicked: root.set("area", "")

                PlasmaComponents3.ToolTip.text: text
                PlasmaComponents3.ToolTip.visible: hovered
            }

            Item {
                Layout.fillWidth: true
            }
        }

        PlasmaComponents3.Label {
            Layout.fillWidth: true
            visible: root.available && root.settings.areaOutside
            text: i18n("The preview area is outside of the connected screens.")
            color: Kirigami.Theme.neutralTextColor
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true

            PlasmaComponents3.Button {
                Layout.fillWidth: true
                text: i18n("Select area…")
                icon.name: "select-rectangular"
                onClicked: {
                    root.plasmoidItem.expanded = false
                    root.backend.selectPreviewArea()
                }
            }

            PlasmaComponents3.Button {
                Layout.fillWidth: true
                text: i18n("Detect automatically")
                icon.name: "edit-find"
                // The popup closes so that it does not cover the slide preview.
                onClicked: {
                    root.plasmoidItem.expanded = false
                    root.backend.detectPreviewArea()
                }
            }
        }

        PlasmaComponents3.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.settings.detection === "found" ? i18n("Last detection: preview found")
                : root.settings.detection === "notfound" ? i18n("Last detection: no slide preview found")
                : root.settings.detection === "searching" ? i18n("Searching…") : ""
            opacity: 0.7
        }

        PlasmaComponents3.CheckBox {
            Layout.fillWidth: true
            text: i18n("Detect area automatically")
            checked: root.available && root.settings.autoDetectArea
            onClicked: root.set("autoDetectArea", checked)
        }

        PlasmaComponents3.CheckBox {
            Layout.fillWidth: true
            text: i18n("Keep spot, highlighter and pointer inside the preview area")
            checked: root.available && root.settings.keepInside
            onClicked: root.set("keepInside", checked)
        }

        PlasmaComponents3.Label {
            Layout.fillWidth: true
            text: i18n("Automatically enable the overlay:")
            wrapMode: Text.WordWrap
        }

        NoWheelComboBox {
            readonly property var triggers: ["off", "mode", "running"]
            Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            model: [i18n("Never"), i18n("While presentation mode is on"),
                    i18n("While a presentation is running")]
            currentIndex: root.available ? triggers.indexOf(root.settings.overlayTrigger) : 0
            onActivated: (index) => root.set("overlayTrigger", triggers[index])
        }

        Kirigami.Separator {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            // The box of the check box sits a little below its top edge.
            Layout.bottomMargin: Kirigami.Units.largeSpacing - (autoCheckBox.indicator?.y ?? 0)
        }

        PlasmaComponents3.CheckBox {
            id: autoCheckBox
            Layout.fillWidth: true
            text: i18n("Enable automatically for these applications")
            checked: root.available && root.settings.autoEnabled
            onClicked: root.set("autoEnabled", checked)
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            enabled: root.available && (root.settings.autoEnabled || root.settings.overlayTrigger === "running")
            spacing: Kirigami.Units.smallSpacing

            // One row per application: name, condition and a button to remove it. Only this
            // list scrolls, the check box above and the row to add applications stay in place.
            PlasmaComponents3.ScrollView {
                id: appScroll

                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(appList.implicitHeight, Kirigami.Units.gridUnit * 8)
                visible: root.appNames.length > 0
                contentWidth: availableWidth

                ColumnLayout {
                    id: appList

                    width: appScroll.availableWidth
                    spacing: Kirigami.Units.smallSpacing

                    Repeater {
                        model: root.appNames

                        RowLayout {
                            id: appRow

                            required property string modelData
                            required property int index
                            // The built-in entries can be disabled instead of removed.
                            readonly property bool builtIn: (root.settings.builtInApps ?? []).includes(modelData)
                            // SoftMaker does not tell when a presentation is running.
                            readonly property var conditions: ["presentation", "fullscreen", "foreground", "off"]
                                .filter(condition => (condition !== "off" || builtIn)
                                    && (condition !== "presentation" || modelData !== "SoftMaker Presentations"))

                            Layout.fillWidth: true

                            PlasmaComponents3.Label {
                                Layout.fillWidth: true
                                text: appRow.modelData
                                elide: Text.ElideMiddle
                            }

                            NoWheelComboBox {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                                readonly property var labels: ({
                                    presentation: i18n("Presentation running"), fullscreen: i18n("Fullscreen"),
                                    foreground: i18n("In foreground"), off: i18n("Disabled")
                                })
                                model: appRow.conditions.map(condition => labels[condition])
                                currentIndex: appRow.conditions.indexOf(
                                    root.settings.appConditions?.[appRow.index] ?? "")
                                onActivated: (index) => root.set("appCondition",
                                    appRow.modelData + "=" + appRow.conditions[index])
                            }

                            PlasmaComponents3.ToolButton {
                                // Invisible instead of hidden, so that the columns stay aligned.
                                opacity: appRow.builtIn ? 0 : 1
                                enabled: !appRow.builtIn
                                icon.name: "edit-delete-remove"
                                text: i18n("Remove %1", appRow.modelData)
                                display: PlasmaComponents3.AbstractButton.IconOnly
                                onClicked: root.set("removeApp", appRow.modelData)

                                PlasmaComponents3.ToolTip.text: text
                                PlasmaComponents3.ToolTip.visible: hovered
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true

                PlasmaComponents3.TextField {
                    Layout.fillWidth: true
                    placeholderText: i18n("Add a window class…")
                    onAccepted: {
                        root.set("addApp", text)
                        clear()
                    }
                }

                NoWheelComboBox {
                    // Adds one of the recently used applications to the list.
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                    model: root.available ? root.settings.recentApps : []
                    currentIndex: -1
                    displayText: i18n("Add…")
                    enabled: count > 0
                    onActivated: (index) => {
                        root.set("addApp", root.settings.recentApps[index])
                        currentIndex = -1
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        reloadApps()
        reloadArea()
    }

    // Show the stored values again after a change.
    onSettingsChanged: {
        reloadApps()
        reloadArea()
    }
}
