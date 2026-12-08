// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md

// Combo box that does not change its value with the mouse wheel: scrolling the applet or one of
// its lists would change settings by accident.
import QtQuick
import org.kde.plasma.components as PlasmaComponents3

PlasmaComponents3.ComboBox {
    Component.onCompleted: {
        // The Plasma style handles the wheel with a mouse area in the background. Without it
        // the wheel reaches the surrounding view and scrolls that.
        for (const child of background.children) {
            if (child instanceof MouseArea)
                child.enabled = false
        }
    }
}
