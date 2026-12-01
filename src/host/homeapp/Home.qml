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
import org.ticktock.themes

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
        pieInput.summonedAt(mode)
        return pie.summonJson(json, x, y, mode, true, held)
    }
    // Opened from another component's widget (The Timepiece's clock): the
    // engine's anchored, hubless fan, apex at (x, y) (rules 4.2, 4.13 to 4.15).
    // Opened by a click on that widget, so in the pointer row's node chain.
    // `zoomKey` is the fan's remembered-zoom key (empty: "home", below).
    function summonHomeFan(json, x, y, form, spanStart, deadRadius, zoomKey) {
        search.reset()
        homeMenu = json
        area.forceActiveFocus()
        pieInput.summonedAt(PieController.NodeChain)
        return pie.summonFanJson(json, x, y, form, spanStart, true, deadRadius, PieController.NodeChain, true, false, zoomKey)
    }

    // The newest level's hub: where the field goes.
    readonly property var hub: pie.levels.length > 0 ? pie.levels[pie.levels.length - 1] : null

    PieController {
        id: pie
        // Its remembered zoom, an accessibility setting kept per device
        // (tick-tock-pie-engine docs/zoom.md): every summon here is the home
        // pie, unless SummonAnchoredKeyed names another element (the
        // Timepiece's fan, "timepiece/home").
        zoomKey: "home"
        // The output's size, not the window's: the layer surface covers the
        // whole output, but until the compositor's first configure after
        // start the window is still 0 by 0, and the first pie was laid out
        // into that (clamped to a corner).
        screen: Qt.rect(0, 0, win.screen ? win.screen.width : win.width, win.screen ? win.screen.height : win.height)
        onClosed: search.reset()
    }
    PieView {
        anchors.fill: parent
        controller: pie
        look: ActiveTheme.look // Ember by default (tick-tock-themes)
        visible: !search.active
    }
    // Stands between the input layer and the pie: while the overlay is up,
    // the pie keeps its aim and mode (rule 2.49), so its input waits.
    QtObject {
        id: pieInput
        readonly property bool open: pie.open
        readonly property bool held: search.active
        // The input layer writes the mode before the intent of the same event.
        property int mode: PieController.NodeChain
        function settle() {
            if (pie.mode !== mode) {
                pie.mode = mode
            }
        }
        function summonedAt(summonMode: int) {
            mode = summonMode
        }
        function pointerMoved(x: real, y: real) {
            if (held) {
                mode = pie.mode
                return
            }
            settle()
            pie.pointerMoved(x, y)
        }
        function pointerPressed(x: real, y: real) { if (!held) { settle(); pie.pointerPressed(x, y) } }
        function pointerReleased(x: real, y: real) { if (!held) { settle(); pie.pointerReleased(x, y) } }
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
