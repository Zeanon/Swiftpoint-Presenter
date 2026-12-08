// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter - See LICENSE.md and README.md
import QtQuick 2.3
import SwiftpointPresenter.Shapes 1.0 as Shapes

// Star spotlight shape
Shapes.Star {
    anchors.fill: parent
    points: Settings.shapes.Star.points
    innerRadius: Settings.shapes.Star.innerRadius

    visible: false
    enabled: false
    antialiasing: true
}
