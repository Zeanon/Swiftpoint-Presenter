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

    function set(key, value) {
        root.backend.setPresentationSetting(key, value)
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

            PlasmaComponents3.ComboBox {
                Layout.fillWidth: true
                model: root.available ? root.settings.screenLabels : []
                currentIndex: root.available
                    ? root.settings.screens.indexOf(root.settings.targetScreen) : -1
                onActivated: (index) => root.set("targetScreen", root.settings.screens[index])
            }
        }

        RowLayout {
            Layout.fillWidth: true

            PlasmaComponents3.TextField {
                id: areaField

                function reload() {
                    // Not "available": it may not be updated yet while the settings change.
                    text = root.settings.area ?? ""
                }

                Layout.fillWidth: true
                placeholderText: i18n("Preview area (x, y, width, height)")
                onEditingFinished: {
                    if (root.available && text !== root.settings.area)
                        root.set("area", text)
                }
                Component.onCompleted: reload()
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
            text: i18n("Keep pointer inside the preview area")
            checked: root.available && root.settings.keepInside
            onClicked: root.set("keepInside", checked)
        }

        PlasmaComponents3.CheckBox {
            Layout.fillWidth: true
            text: i18n("Enable automatically for these applications")
            checked: root.available && root.settings.autoEnabled
            onClicked: root.set("autoEnabled", checked)
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            enabled: root.available && root.settings.autoEnabled
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true

                PlasmaComponents3.TextField {
                    id: appsField

                    function reload() {
                        text = root.settings.apps?.join(", ") ?? ""
                    }

                    Layout.fillWidth: true
                    placeholderText: i18n("Window classes, separated by commas")
                    onEditingFinished: {
                        if (root.available && text !== root.settings.apps.join(", "))
                            root.set("apps", text)
                    }
                    Component.onCompleted: reload()
                }

                PlasmaComponents3.ComboBox {
                    // Adds one of the recently used applications to the list.
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                    model: root.available ? root.settings.recentApps : []
                    currentIndex: -1
                    displayText: i18n("Add…")
                    enabled: count > 0
                    onActivated: (index) => {
                        const app = root.settings.recentApps[index]
                        root.set("apps", root.settings.apps.concat([app]).join(", "))
                        currentIndex = -1
                    }
                }
            }

            PlasmaComponents3.CheckBox {
                Layout.fillWidth: true
                text: i18n("Only while a presentation is running")
                checked: root.available && root.settings.presentationOnly
                onClicked: root.set("presentationOnly", checked)
            }
        }
    }

    // Show the stored values again after a change, but do not disturb typing.
    onSettingsChanged: {
        if (!areaField.activeFocus)
            areaField.reload()
        if (!appsField.activeFocus)
            appsField.reload()
    }
}
