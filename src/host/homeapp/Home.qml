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
import org.ticktock.controls

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: pie
    property alias controls: controls
    property alias input: area
    property alias search: search
    property string homeMenu: ""
    /// The media player source, or null without the controls' desktop module.
    readonly property QtObject media: mediaLoader.item ? mediaLoader.item.source : null
    /// Why the pie last closed (a test hook, LastClose on D-Bus).
    property string lastClose: ""
    // ticktockrc [Home] TypeToSearch, set by the host at each summon.
    property bool typeToSearch: true

    /// The context trigger over an aimed app slice: its app-icon pie at
    /// (x, y), this window's coordinates (the host calls tick-tock-context-pies'
    /// ShowAppActions).
    signal appContextRequested(string app, real x, real y)
    signal contextReopenRequested(real x, real y)
    /// The clipboard reel's More orbit: the marked entry's pie (main.cpp).
    signal clipboardMoreRequested(int menuIndex, real x, real y)
    /// The open pie is the clipboard reel or an entry's pie (summonClipboard).
    property bool clipboardOpen: false
    signal pieCloseFinished()
    // The hub's way back to a context pie (SummonFromContext).
    Connections {
        target: pie
        ignoreUnknownSignals: true // engines without it
        function onBackRequested(x, y) { win.contextReopenRequested(x, y) }
    }

    // The app of the aimed slice of the newest level, or of the reel's item
    // at its marker; with where its pie goes for the keyboard. Empty: none.
    // (Indexed loops: a for-of over a QVariantList property yields nothing in
    // a binding on Qt 6.10.)
    function aimedApp() {
        const levels = pie.levels
        if (levels.length === 0) {
            return null
        }
        const level = levels[levels.length - 1]
        const slices = level.slices
        const reel = controls.activeType === "reel" && controls.reel
        for (let i = 0; i < slices.length; ++i) {
            const s = slices[i]
            if (reel ? s.index === controls.reel.markerMenuIndex : s.aimed) {
                if (!s.enabled || !s.id.startsWith("app:")) {
                    return null
                }
                if (reel) {
                    return { app: s.id.slice(4), x: level.x, y: level.y }
                }
                const r = (Math.max(level.innerRadius, level.hubRadius) + level.radius) / 2
                const a = s.center * Math.PI / 180
                return { app: s.id.slice(4), x: level.x + r * Math.sin(a), y: level.y - r * Math.cos(a) }
            }
        }
        return null
    }

    // The home ring made and drawn once, out of sight, for the host's
    // warm-up (main.cpp, warmUp()): a controller and a view of its own, so the
    // pie's state, its signals and everything bound to them stay untouched.
    // A rehearsal is no open pie (the engine's `rehearsal`, docs/one-pie.md),
    // makes no sound and does not move. Its opacity is above what the scene
    // graph leaves out (0.001) and rounds to nothing in the surface's 8 bits
    // (0.46 / 255). To screen readers it is not there: the look is `inert`
    // and announces nothing.
    /// What the rehearsal's look announced, for the host's log and the tests.
    property string rehearsalSaid: ""
    function rehearse(json) {
        rehearsalSaid = ""
        rehearsal.json = json
        rehearsal.active = true
    }
    function endRehearsal() {
        rehearsal.active = false
        rehearsal.json = ""
    }
    Loader {
        id: rehearsal
        property string json
        active: false
        anchors.fill: parent
        opacity: 0.0018
        sourceComponent: PieView {
            // (Guards: looks without these.)
            onLookItemChanged: {
                if (lookItem && "inert" in lookItem) {
                    lookItem.inert = true
                }
                if (lookItem && "announced" in lookItem) {
                    lookItem.announced.connect((text) => { win.rehearsalSaid += text + "|" })
                }
            }
            controller: PieController {
                id: rehearsalPie
                zoomKey: pie.zoomKey // the size the pie will have
                recordDims: false
                screen: pie.screen
            }
            look: ActiveTheme.look
            soundMuted: true
            motionScale: 0
            Component.onCompleted: {
                rehearsalPie.rehearsal = true // the host checked the engine has it
                rehearsalPie.summonJson(rehearsal.json, pie.screen.width / 2, pie.screen.height / 2, PieController.NodeChain, true, false)
                // The search's copies of the ring too, for the first letter typed.
                overlay.prepare(rehearsalPie.levels[0])
            }
        }
    }

    /// The next pie takes a context pie's place, which will have folded by
    /// `when` (milliseconds since 1970): not seen before. A look without it
    /// shows the pie at once.
    function appearAt(when) {
        const look = pieView.lookItem
        if (look && "swapAt" in look) {
            look.swapAt = when
        }
    }
    function summonHome(json, x, y, mode, held) {
        clipboardOpen = false
        search.reset()
        homeMenu = json
        area.forceActiveFocus()
        pieInput.summonedAt(mode)
        return pie.summonJson(json, x, y, mode, true, held)
    }
    // Meta+V: the clipboard reel, or an entry's pie from its More orbit
    // (main.cpp, clipboardservice.h). Not the home pie: no search behind it.
    function summonClipboard(json, x, y) {
        search.reset()
        clipboardOpen = true
        area.forceActiveFocus()
        pieInput.summonedAt(PieController.NodeChain)
        return pie.summonJson(json, x, y, PieController.NodeChain, false, false)
    }
    // Opened from another component's widget (The Timepiece's clock): the
    // engine's anchored, hubless fan, apex at (x, y) (rules 4.2, 4.13 to 4.15).
    // Opened by a click on that widget, so in the pointer row's node chain.
    // `zoomKey` is the fan's remembered-zoom key (empty: "home", below).
    function summonHomeFan(json, x, y, form, spanStart, deadRadius, zoomKey) {
        clipboardOpen = false
        search.reset()
        homeMenu = json
        area.forceActiveFocus()
        pieInput.summonedAt(PieController.NodeChain)
        return pie.summonFanJson(json, x, y, form, spanStart, true, deadRadius, PieController.NodeChain, true, false, zoomKey)
    }

    // Opens the ring at `path` (ids from the root) in the open home pie, as
    // choosing each slice in turn would (LW-57: a ring found by the search).
    function openRing(path) {
        area.forceActiveFocus()
        while (pie.levels.length > 1) {
            pie.back()
        }
        let item = JSON.parse(homeMenu).menu
        for (const id of path) {
            const index = (item.items || []).findIndex((c) => c.id === id)
            if (index < 0 || !pie.open) {
                return false
            }
            pie.chooseItem(index)
            item = item.items[index]
        }
        return true
    }

    // The overlay with `text` typed in, over the open home pie (the host's
    // Search(text, x, y) over D-Bus).
    function startSearch(text) {
        if (!pie.open) {
            return false
        }
        search.start(text)
        overlay.forceActiveFocus()
        return true
    }

    // The newest level, for the search that takes its place: where its hub is
    // and its slices. Not a reel's or a control's until there is a search:
    // each read converts every slice, and All apps has hundreds.
    readonly property var hub: {
        if (pie.controlActive && !search.active && overlay.morph <= 0) {
            return null
        }
        const levels = pie.levels
        return levels.length > 0 ? levels[levels.length - 1] : null
    }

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
        // The input in use, as the input layer writes it on its controller,
        // the wrapper below (IN-1): the flip hint reads for it.
        input: pieInput.input
        onClosed: (reason) => {
            win.lastClose = reason === PieController.Swap ? "swap" : reason === PieController.Chosen ? "chosen"
                : reason === PieController.Cancelled ? "cancelled" : "dismissed"
            search.reset()
        }
    }
    // The controls in the pie's place (tick-tock-controls): a level of more
    // than eight items, All apps and a long Apps group, opens as the A to Z
    // reel instead of the engine's list (rules 2.15 and 2.21).
    ControlHost {
        id: controls
        pie: pie
        // The reel's More corner orbit (tick-tock-controls#76; the
        // maintainer's decision of 2026-12-13): the context pie of the item at
        // the marker. Set only where the controls have it, so an older build
        // still loads this window.
        Component.onCompleted: {
            if ("moreEnabled" in controls) {
                controls.moreEnabled = true
            }
        }
    }
    // What the Music slice's control controls, and its volume dial's binding.
    // Only where the controls have a music control.
    Loader {
        id: mediaLoader
        active: "mediaSource" in controls
        source: "Media.qml"
        visible: false
        onLoaded: {
            controls.mediaSource = item.source
            controls.bindings = [item.volume]
        }
    }
    // The input in use, for the controls' per-input behaviour (the reel's
    // momentum threshold: mouse or touchpad 14 items/s, touch or pen 8;
    // tick-tock-controls#78). Bound only where the controls have it.
    Binding {
        target: controls
        property: "input"
        value: pieInput.input
        when: "input" in controls
    }
    Connections {
        target: controls
        ignoreUnknownSignals: true // controls without the More orbit
        // The app at the reel's marker, its app-icon pie at the orbit.
        function onMoreRequested(menuIndex, at) {
            if (win.clipboardOpen) {
                win.clipboardMoreRequested(menuIndex, at.x, at.y)
                return
            }
            const aimed = win.aimedApp()
            if (aimed) {
                win.appContextRequested(aimed.app, at.x, at.y)
            }
        }
    }
    PieView {
        id: pieView
        anchors.fill: parent
        controller: pie
        look: ActiveTheme.look // Ember by default (tick-tock-themes)
        // Hand-off: the slices' icons and labels are the overlay's flying
        // copies from the first frame of the morph (and back on the last frame
        // of the way out), so each is drawn once; the disc, borders, rim and
        // ticks fade with the morph.
        slicesContentHidden: overlay.morph > 0
        opacity: 1 - overlay.morph // not `visible`: the look still runs its motions
        // The look's close has played (tick-tock-pie-engine docs/looks.md,
        // "Closing"): only now may the host take the surface away.
        onCloseFinished: win.pieCloseFinished()
    }
    ControlLayer {
        anchors.fill: parent
        host: controls
        motionScale: AnimationSpeed.motionScale
        // Typing over a reel searches, as over the pie (rule 2.44;
        // interpretation, docs/status.md): it waits under the overlay too.
        visible: !search.active
    }
    // Stands between the input layer and the controls (which pass the pie's
    // input on to it): while the overlay is up, the pie keeps its aim and
    // mode (rule 2.49), so its input waits.
    QtObject {
        id: pieInput
        readonly property bool open: pie.open
        // Written by the input layer (tick-tock-input's PieInputArea, IN-1):
        // "mouse", "touchpad", "touch", "pen", "keyboard" or "controller".
        property string input: "mouse"
        // The input layer reads these to pick its "when" rows: without
        // controlActive, scrolling never turns the reel (rule 2.9).
        readonly property bool controlActive: controls.controlActive && !held
        readonly property bool pullAimed: controls.pullAimed && !held
        // The reel's letters keep the pointer of the press on them until it is
        // let go (the maintainer, 2026-12-18); the input layer holds back
        // everything else meanwhile. Only where the controls say so.
        readonly property bool ownsPointer: controls.ownsPointer === true && !held
        readonly property bool held: search.active
        // The activate key held down or let go (tick-tock-input#32), passed on
        // to the controls where they take it (tick-tock-controls#43). Under
        // the overlay it is only ever let go.
        function activationHeld(down: bool) {
            if (typeof controls.activationHeld === "function") {
                controls.activationHeld(down && !held)
            }
        }
        // The input layer writes the mode before the intent of the same event.
        property int mode: PieController.NodeChain
        function settle() {
            if (pie.mode !== mode) {
                controls.mode = mode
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
            controls.pointerMoved(x, y)
        }
        function pointerPressed(x: real, y: real) { if (!held) { settle(); controls.pointerPressed(x, y) } }
        function pointerReleased(x: real, y: real) { if (!held) { settle(); controls.pointerReleased(x, y) } }
        // A touch stroke dropped without a release (a second finger, a hold
        // lifted, IN-2): the press ends and chooses nothing. Passed on where
        // the controls and the engine have it.
        function pointerCancelled() {
            if (typeof controls.pointerCancelled === "function") {
                controls.pointerCancelled()
            } else if (typeof pie.pointerCancelled === "function") {
                pie.pointerCancelled()
            }
        }
        // Meta tapped with the pie open (tick-tock-input's matrix version 11,
        // the maintainer's decision of 2026-12-07, HS-18): the whole pie
        // closes, the search with it (pie.onClosed), from any level.
        function dismiss() { pie.dismiss() }
        function step(delta: int) { if (!held) { settle(); controls.step(delta) } }
        function select() { if (!held) { settle(); controls.select() } }
        function back() { if (!held) { settle(); controls.back() } }
        function zoomBy(notches: int) { if (!held) { settle(); controls.zoomBy(notches) } }
        function quickSelect(shortcut: string): bool { settle(); return controls.quickSelect(shortcut) }
        // A control's own input (the reel's spin and letters).
        function turn(notches: real) { if (!held) { controls.turn(notches) } }
        function twist(degrees: real) { if (!held) { controls.twist(degrees) } }
        function jump(delta: int) { if (!held) { controls.jump(delta) } }
        function aim(angle: real, tilt: real) { if (!held) { controls.aim(angle, tilt) } }
        function pull(amount: real) { if (!held) { controls.pull(amount) } }
        function step2(delta: int) { if (!held) { controls.step2(delta) } }
        // Tab, Space and Ctrl+Enter on an open control (tick-tock-input's
        // matrix versions 13 to 15), where the controls take them.
        function stepStop(delta: int) { if (!held && typeof controls.stepStop === "function") { controls.stepStop(delta) } }
        function primaryAction() { if (!held && typeof controls.primaryAction === "function") { controls.primaryAction() } }
        function secondaryAction() { if (!held && typeof controls.secondaryAction === "function") { controls.secondaryAction() } }
        // The context trigger on the open pie (tick-tock-input's item-context,
        // the maintainer's decision of 2026-12-02): over an aimed app slice
        // (the Apps rings, Favorites, Recent, the All apps reel's item at its
        // marker) its app-icon pie, at the trigger (or at the slice, from the
        // keyboard: -1, -1); anywhere else Back, as rule 1.12 has it.
        function itemContext(x: real, y: real) {
            if (held) {
                return
            }
            // No settle(): the trigger chooses nothing, so it writes no mode.
            const aimed = win.aimedApp()
            if (aimed) {
                win.appContextRequested(aimed.app, x < 0 ? aimed.x : x, y < 0 ? aimed.y : y)
            } else {
                controls.back()
            }
        }
    }
    PieInputArea {
        id: area
        anchors.fill: parent
        controller: pieInput
        focus: true
        // Only while a pie is open (IN-15): hidden, the input layer lets go of
        // a held activate key and forgets the pointer, whichever way the pie
        // closed. Shown again, it takes the keys back (the search, when it is
        // up, has them instead).
        visible: pie.open
        onVisibleChanged: if (visible && !search.active) forceActiveFocus()
        // Before the input layer sees the key: a letter or number typed into
        // the open pie starts the search (rule 2.44); combinations with Ctrl,
        // Alt or Meta go on to the pie as quick-selects (rule 2.35).
        Keys.onPressed: (event) => {
            // A letter over an open A to Z reel spins it there first; only a
            // letter it does not take starts the search (LW-53;
            // tick-tock-controls' typeLetter).
            if (pie.open && controls.activeType === "reel" && typeof controls.typeLetter === "function"
                    && search.isSearchKey(event.text, event.modifiers) && controls.typeLetter(event.text)) {
                event.accepted = true
                return
            }
            if (win.typeToSearch && !win.clipboardOpen && pie.open && search.isSearchKey(event.text, event.modifiers)) {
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
        // A ring found by the search (LW-57): the pie, from its root, opens there.
        onSubmenuRequested: (path) => win.openRing(path)
        // A result chosen chimes as a slice does (maintainer, 2026-12-17).
        onChosen: {
            const look = pieView.lookItem
            if (look && look.sounds && typeof look.sounds.play === "function")
                look.sounds.play("select")
        }
        onCloseRequested: pie.dismiss()
    }
    SearchOverlay {
        id: overlay
        anchors.fill: parent
        controller: search
        hubX: win.hub ? win.hub.x : width / 2
        hubY: win.hub ? win.hub.y : height / 2
        pieLevel: win.hub
        motionScale: AnimationSpeed.motionScale
        // An input module from before matrix format 16 has no GestureValues.
        pressHoldMs: typeof GestureValues === "undefined" ? 500 : GestureValues.pressHoldMs
        pressHoldDistance: typeof GestureValues === "undefined" ? 12 : GestureValues.pressHoldDistance
        // A quick-select still selects the pie's slices (rule 2.44). A leaf
        // runs and the pie closes; a submenu opens, so the pie comes back
        // with it.
        onQuickSelect: (combination) => {
            if (controls.quickSelect(combination) && pie.open) {
                search.reset()
                area.forceActiveFocus()
            }
        }
    }
}
