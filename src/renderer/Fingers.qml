// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How many fingers are on a surface, for its HoldAreas: a second one ends a
// press (the gesture vocabulary's rule 4). It lies over the whole surface, so
// that it hears of every finger, and takes nothing from what is below it.
//
// The same file is in tick-tock-windows, tick-tock-home-search,
// tick-tock-notifications and tick-tock-shell.
import QtQuick

Item {
    readonly property bool several: first.active && second.active

    anchors.fill: parent
    z: 10000

    // Two alike on one item each follow a finger of their own.
    PointHandler {
        id: first
        acceptedDevices: PointerDevice.TouchScreen
    }
    PointHandler {
        id: second
        acceptedDevices: PointerDevice.TouchScreen
    }
}
