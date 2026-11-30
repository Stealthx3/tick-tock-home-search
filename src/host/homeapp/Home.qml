// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The home pie's surface: the engine's pie driven by the input layer, and the
// search overlay that typing swaps in for it, in the same place (artbook rule
// 2.44). The pie stays open underneath with its aim, so Backspace on an empty
// field or Esc brings it back exactly as it was (rule 2.49).

import QtQuick
import org.ticktock.pieengine
import org.ticktock.input
import org.ticktock.homesearch

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: pie
    property alias input: area
    property alias search: search
    property string homeMenu: ""

    function summonHome(json, x, y, mode, held) {
        search.reset()
        homeMenu = json
        area.forceActiveFocus()
        pieInput.summonedAt(x, y, mode)
        return pie.summonJson(json, x, y, mode, true, held)
    }

    // The newest level's hub: where the field goes.
    readonly property var hub: pie.levels.length > 0 ? pie.levels[pie.levels.length - 1] : null

    PieController {
        id: pie
        screen: Qt.rect(0, 0, win.width, win.height)
        onClosed: search.reset()
    }
    PieView {
        anchors.fill: parent
        controller: pie
        visible: !search.active
    }
    // WORKAROUND until tick-tock-input ignores pointer reports that are not
    // motion (docs/status.md, Interface needs): Qt Quick re-sends a hover at
    // the unchanged pointer position whenever the scene changes under it,
    // and the input layer takes it for the mouse or touchpad moving, which
    // switches the mode and aims the hub. After every arrow key the keyboard's
    // aim was lost while the pointer rested on the pie, as it does after Meta.
    // This stands between the input layer and the pie and drops a pointer
    // move at the last position, with the mode change that came with it.
    QtObject {
        id: pieInput
        readonly property bool open: pie.open
        // The input layer writes the mode before the intent of the same event.
        property int mode: PieController.NodeChain
        property real lastX: NaN
        property real lastY: NaN
        function settle() {
            if (pie.mode !== mode) {
                pie.mode = mode
            }
        }
        function moved(x: real, y: real): bool {
            const same = x === lastX && y === lastY
            lastX = x
            lastY = y
            return !same
        }
        function summonedAt(x: real, y: real, summonMode: int) {
            lastX = x
            lastY = y
            mode = summonMode
        }
        // While the overlay is up, the pie keeps its aim (rule 2.49): its
        // input waits.
        readonly property bool held: search.active
        function pointerMoved(x: real, y: real) {
            if (held) {
                mode = pie.mode
            } else if (moved(x, y)) {
                settle()
                pie.pointerMoved(x, y)
            } else {
                mode = pie.mode // not motion: the active input stays
            }
        }
        function pointerPressed(x: real, y: real) { if (!held) { moved(x, y); settle(); pie.pointerPressed(x, y) } }
        function pointerReleased(x: real, y: real) { if (!held) { moved(x, y); settle(); pie.pointerReleased(x, y) } }
        function step(delta: int) { if (!held) { settle(); pie.step(delta) } }
        function select() { if (!held) { settle(); pie.select() } }
        function back() { if (!held) { settle(); pie.back() } }
        function zoomBy(notches: int) { if (!held) { settle(); pie.zoomBy(notches) } }
        function quickSelect(shortcut: string): bool { settle(); return pie.quickSelect(shortcut) }
    }
    PieInputArea {
        id: area
        anchors.fill: parent
        controller: pieInput
        focus: true
        // Before the input layer sees the key: a letter or number typed into
        // the open pie starts the search (rule 2.44); combinations with Ctrl,
        // Alt or Meta go on to the pie as quick-selects (rule 2.35).
        Keys.onPressed: (event) => {
            if (pie.open && search.isSearchKey(event.text, event.modifiers)) {
                search.start(event.text)
                overlay.forceActiveFocus()
                event.accepted = true
            }
        }
    }
    SearchController {
        id: search
        shellMenu: win.homeMenu
        onRestoreRequested: area.forceActiveFocus()
        onCloseRequested: pie.dismiss()
    }
    SearchOverlay {
        id: overlay
        anchors.fill: parent
        controller: search
        hubX: win.hub ? win.hub.x : width / 2
        hubY: win.hub ? win.hub.y : height / 2
        // A quick-select still selects the pie's slices (rule 2.44). A leaf
        // runs and the pie closes; a submenu opens, so the pie comes back
        // with it.
        onQuickSelect: (combination) => {
            if (pie.quickSelect(combination) && pie.open) {
                search.reset()
                area.forceActiveFocus()
            }
        }
    }
}
