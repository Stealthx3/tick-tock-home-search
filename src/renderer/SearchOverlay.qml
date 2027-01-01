// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Colors from the active theme (Ember by default, artbook 5.13, rule 1.17)
// through tick-tock-themes' ThemePalette, the palette roles mapped to theme
// tokens (an interim bridge: the overlay's own look is for the artbook to
// draw and tick-tock-themes to carry; rules 1.17 to 1.19). Do not design
// here. Never `id: palette`: an item's own `palette` property shadows it
// inside delegates.
//
// One panel (plates pp. 59 to 63): the field where the hub was, the list
// beside it. Its height is the replaced pie's (the diameter at its zoom, a fan's
// and a corner's too, HS-08) and its width follows the plate's shape (rule 2.44,
// maintainer 2026-12-04); results that do not fit scroll. Inner sizes are the
// plates' at a width of 680 and scale with it, to no less than 0.6 of them so
// text stays readable in a small fan (PLACEHOLDER). No key hints (maintainer,
// 2026-12-04). The swap's timing (120 ms) is the motion studies' guess.

import QtQuick
import QtQuick.Controls.impl as ControlsImpl
import QtQuick.Shapes
import org.ticktock.themes

FocusScope {
    id: overlay

    required property SearchController controller
    /// Where the replaced pie's hub was, in this item's coordinates.
    property real hubX: width / 2
    property real hubY: height / 2
    /// The replaced pie's level, as PieController.levels gives it (radius,
    /// spanStart, span): its size and form. Null: the plate's own size.
    property var pieLevel: null
    /// Effects speed, as PieView's: 0 turns animation off.
    property real motionScale: 1
    /// A press and hold on a result, its context trigger (rule 2.17): the
    /// gesture vocabulary's shared values, which the host gives from
    /// tick-tock-input's GestureValues. This module does not need that one.
    property int pressHoldMs: 500
    property real pressHoldDistance: 12

    /// A key the overlay does not handle: a Ctrl, Alt or Meta combination,
    /// which still selects the pie's slices (rule 2.44).
    signal quickSelect(string combination)

    // The morph (motion study "Typing searches", authored values): the first
    // key turns the hub into the field and the slices into the list, the
    // slices flying to their rows (the maintainer's choice); the best match is
    // aimed 60 ms after it starts; Backspace to the pie plays it back. The
    // study's 120 ms is lengthened to 160 so the flight reads (interpretation).
    // Shown times are the authored ones times the effects speed; 0 cuts.
    property real morph: controller.active ? 1 : 0
    Behavior on morph { NumberAnimation { duration: 160 * overlay.motionScale; easing.type: Easing.OutCubic } }
    /// 0 until the best match is aimed (the pre-aim), then 1.
    property real aim: 0
    Timer {
        id: aimDelay
        interval: 60 * overlay.motionScale
        onTriggered: aimIn.restart()
    }
    NumberAnimation { id: aimIn; target: overlay; property: "aim"; to: 1; duration: 60 * overlay.motionScale }
    readonly property bool searching: controller.active
    onSearchingChanged: {
        if (searching) {
            flyTargets = ({}) // a new session: no row of an earlier one
            aimIn.stop()
            aim = 0
            aimDelay.restart()
        }
    }

    visible: morph > 0
    /// The panel, the field and the list grow out of the hub's place.
    readonly property real growth: 0.3 + 0.7 * morph

    // Where each result row's icon and title end up, by the id of the slice
    // it comes from (the final layout, whatever the growth now is); kept
    // after the rows go so that Backspace flies them back.
    property var flyTargets: ({})
    property var liveRows: ({})
    function registerRow(id, tile, title) {
        liveRows[id] = {tile: tile, title: title}
        captureTimer.restart()
    }
    // A row that is gone is simply a null item here: the capture drops it,
    // so no delegate has to call back into the overlay while it is torn down.
    Component.onDestruction: {
        captureTimer.stop()
        aimDelay.stop()
        aimIn.stop()
        liveRows = ({})
        flyTargets = ({})
    }
    Timer {
        id: captureTimer
        interval: 16
        onTriggered: {
            if (!overlay.controller.active) {
                return
            }
            const out = {}
            for (const id in overlay.liveRows) {
                const r = overlay.liveRows[id]
                // A destroyed delegate's item is not null in JS, but it has no
                // properties any more.
                if (!r.tile || r.tile.width === undefined || !r.title || r.title.width === undefined) {
                    delete overlay.liveRows[id] // its delegate is gone
                    continue
                }
                // In the list's own coordinates: the final layout, whatever
                // the growth is now.
                const ip = r.tile.mapToItem(resultsView, r.tile.width / 2, r.tile.height / 2)
                const tp = r.title.mapToItem(resultsView, 0, r.title.height / 2)
                if (ip.y < 0 || ip.y > resultsView.height) {
                    continue // a row scrolled out of sight: its slice just fades
                }
                out[id] = {
                    ix: resultsView.x + ip.x, iy: resultsView.y + ip.y, iw: r.tile.width * 0.7,
                    tx: resultsView.x + tp.x, ty: resultsView.y + tp.y
                }
            }
            overlay.flyTargets = out
        }
    }

    /// Brings a Repeater over `names` (a ListModel of keys) to `list`: the
    /// items whose key stays are kept, moved to their place and told their new
    /// data (`modelData`) where it changed; the others go; new ones are made.
    function keep(names, repeater, list, keyOf) {
        const keys = list.map(keyOf)
        for (let i = names.count - 1; i >= 0; --i) {
            if (keys.indexOf(names.get(i).key) < 0) {
                names.remove(i)
            }
        }
        for (let i = 0; i < keys.length; ++i) {
            let at = i
            while (at < names.count && names.get(at).key !== keys[i]) {
                ++at
            }
            if (at >= names.count) {
                names.insert(i, { key: keys[i] })
            } else if (at !== i) {
                names.move(at, i, 1)
            }
            const item = repeater.itemAt(i)
            if (JSON.stringify(item.modelData) !== JSON.stringify(list[i])) {
                item.modelData = list[i]
            }
        }
    }
    /// A result row before it is told what it shows.
    readonly property var blankRow: ({key: "", text: "", subtext: "", icon: "", shortcut: "", heading: "", best: false, sliceId: "",
                                      answer: false, enabled: true, actions: [], actionIcons: []})

    ThemePalette { id: themePalette }

    // Accessibility (Phase 7.1): the panel is a pane holding the search field
    // and the result list; a change in the result count is announced politely.
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Search")
    Accessible.ignored: !controller.active
    Timer {
        id: countAnnouncer
        interval: 500
        onTriggered: if (overlay.controller.active && !overlay.controller.querying) {
            const n = overlay.controller.resultCount
            overlay.Accessible.announce(n === 0 ? qsTr("No results") : n === 1 ? qsTr("1 result") : qsTr("%1 results").arg(n))
        }
    }
    Connections {
        target: overlay.controller
        function onGroupsChanged() { if (overlay.controller.query !== "") countAnnouncer.restart() }
        function onSelectionChanged() {
            const now = overlay.controller.selectedIndex + "/" + overlay.controller.actionIndex
            if (now !== selectionAnnouncer.last) {
                selectionAnnouncer.last = now
                selectionAnnouncer.restart()
            }
        }
    }
    // Up, Down, Tab and the actions move no keyboard focus (the field keeps
    // it): the row or action now selected is announced instead (HS-04).
    Timer {
        id: selectionAnnouncer
        property string last
        interval: 150
        onTriggered: {
            const c = overlay.controller
            if (!c.active || c.selectedGroup < 0) {
                return
            }
            const row = c.groups[c.selectedGroup].rows[c.selectedRow]
            if (c.actionsShown && c.actionIndex >= 0) {
                overlay.Accessible.announce(qsTr("%1, action of %2").arg(row.actions[c.actionIndex]).arg(row.text))
                return
            }
            const what = row.subtext.length > 0 ? row.text + ", " + row.subtext : row.text
            overlay.Accessible.announce(qsTr("%1, %2 of %3").arg(what).arg(c.selectedIndex + 1).arg(c.resultCount))
        }
    }

    focus: controller.active
    // Input only while the search is up. Esc gives the pie back at once (rule
    // 2.49), but the overlay stays visible while it fades out over it, and
    // its rows' and field's mouse areas took a click meant for the pie; the
    // fade then hid them mid-press and the click was lost.
    enabled: controller.active
    Keys.onPressed: (event) => handleKey(event)
    // Every key the field takes, from the overlay or from the text input
    // that holds the keyboard focus for input methods (below).
    function handleKey(event) {
        // A key still held from the one that started the search repeats while
        // the pie turns into the list: not typing (a late release looks like
        // a repeat on a slow frame).
        if (event.isAutoRepeat && overlay.morph < 1) {
            event.accepted = true
            return
        }
        // Backspace held to clear the query stops at an empty field: only a
        // fresh press brings back the pie (HS-19).
        if (event.isAutoRepeat && event.key === Qt.Key_Backspace && overlay.controller.query === "" && overlay.controller.chip === "") {
            event.accepted = true
            return
        }
        // The keyboard's context trigger (rule 2.18) on the selected row: an
        // app's opens its app-icon pie, at the field (interpretation).
        if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
            overlay.controller.requestSelectedAppContext(overlay.fieldCenter.x, overlay.fieldCenter.y)
            event.accepted = true
            return
        }
        if (overlay.controller.keyPressed(event.key, event.text, event.modifiers)) {
            event.accepted = true
        } else {
            overlay.quickSelect(overlay.controller.combination(event.key, event.modifiers))
            event.accepted = true // held while a pie is open (rule 1.11)
        }
    }

    // Holds the pointer while the overlay is up (rule 1.11).
    MouseArea {
        anchors.fill: parent
        enabled: overlay.controller.active
        acceptedButtons: Qt.AllButtons
    }

    // Width over height of the panel on the plate (p. 59).
    readonly property real plateRatio: 1.35
    // The pie as drawn reaches past the engine's radius (Ember's glass disc
    // to 1.129 of it): the visible outer radius is the level's radius times
    // ActiveTheme.outerRadiusFactor (themes#89); 1.129 until that is pinned.
    readonly property real rimFactor: ActiveTheme.outerRadiusFactor > 0 ? ActiveTheme.outerRadiusFactor : 1.129
    readonly property real pieRadius: {
        if (!pieLevel || !(pieLevel.radius > 0)) {
            return 0
        }
        return pieLevel.outerRadius > 0 ? pieLevel.outerRadius : pieLevel.radius * rimFactor
    }
    // The panel is as tall as the replaced pie at full size, a fan's and a
    // corner's too (HS-08, the maintainer's decision: a fan's quarter or half
    // height was cramped); the panel is shifted inward from the screen's
    // edges where it would be cut off, still tied to the hub.
    readonly property real pieHeight: pieRadius > 0 ? 2 * pieRadius : 0
    // Whole pixels for the layout (HS-07): a 1 px border and text on half
    // pixels blur. The growth while it opens stays a transform.
    readonly property real panelHeight: Math.round(Math.min(height, pieHeight > 0 ? pieHeight : 680 / plateRatio))
    readonly property real panelWidth: Math.round(Math.min(width, panelHeight * plateRatio))
    readonly property real plateScale: Math.max(0.6, panelWidth / 680)
    readonly property real inset: Math.round(10 * plateScale)
    readonly property real fieldWidth: panelWidth - 2 * inset
    // Even, so that the field's middle (where the hub was) is a whole pixel too.
    readonly property real fieldHeight: 2 * Math.round(28 * plateScale)
    readonly property real fieldInner: 2 * Math.round(22 * plateScale)
    readonly property real cornerRadius: Math.round(18 * plateScale)
    readonly property real headerHeight: Math.round(30 * plateScale)
    readonly property real rowHeight: Math.round(58 * plateScale)
    readonly property real bigRowHeight: Math.round(64 * plateScale)
    readonly property real answerRowHeight: Math.round(92 * plateScale)
    readonly property real actionsRowHeight: Math.round(104 * plateScale)
    readonly property real iconTile: Math.round(38 * plateScale)
    readonly property real iconTileRadius: 10 * plateScale
    readonly property real queryTextSize: 24 * plateScale
    readonly property real titleSize: 19 * plateScale
    readonly property real answerSize: 34 * plateScale
    readonly property real subtitleSize: 14 * plateScale
    readonly property real buttonHeight: Math.round(32 * plateScale)
    readonly property real gap: Math.round(8 * plateScale)
    readonly property real margin: Math.round(12 * plateScale)
    // The field is where the hub was, the list below it; where the panel
    // would leave the screen there, the list goes above.
    readonly property bool listBelow: hubY - inset - fieldHeight / 2 + panelHeight <= height

    // The field's middle, where the keyboard's app-icon pie opens.
    readonly property point fieldCenter: Qt.point(field.x + field.width / 2, field.y + field.height / 2)

    // The replaced pie's outline, dotted, behind the panel (plates).
    Shape {
        preferredRendererType: Shape.CurveRenderer // smooth dotted ring, no MSAA
        visible: overlay.pieRadius > 0
        anchors.fill: parent
        opacity: 0.6 * overlay.morph
        ShapePath {
            strokeColor: themePalette.highlight
            strokeWidth: 2
            strokeStyle: ShapePath.DashLine
            dashPattern: [1, 4]
            fillColor: "transparent"
            PathAngleArc {
                centerX: overlay.hubX; centerY: overlay.hubY
                radiusX: overlay.pieRadius; radiusY: overlay.pieRadius
                startAngle: overlay.pieLevel ? overlay.pieLevel.spanStart - 90 : 0
                sweepAngle: overlay.pieLevel && overlay.pieLevel.span > 0 ? overlay.pieLevel.span : 360
            }
        }
    }

    // The panel the field and the list share.
    Rectangle {
        id: panel
        antialiasing: true
        opacity: overlay.morph
        transform: Scale { origin.x: overlay.hubX - panel.x; origin.y: overlay.hubY - panel.y; xScale: overlay.growth; yScale: overlay.growth }
        objectName: "panel"
        width: overlay.panelWidth
        height: overlay.panelHeight
        x: Math.round(Math.max(0, Math.min(overlay.width - width, overlay.hubX - width / 2)))
        y: Math.round(Math.max(0, Math.min(overlay.height - height, overlay.listBelow
            ? overlay.hubY - overlay.inset - overlay.fieldHeight / 2
            : overlay.hubY + overlay.inset + overlay.fieldHeight / 2 - height)))
        radius: overlay.cornerRadius
        color: themePalette.window
        border.color: themePalette.mid
    }

    // The field, where the hub was (rule 2.44).
    Rectangle {
        id: field
        antialiasing: true
        Accessible.role: Accessible.EditableText
        Accessible.name: qsTr("Search")
        Accessible.description: overlay.controller.query
        Accessible.editable: true
        Accessible.focusable: true
        Accessible.focused: overlay.activeFocus
        opacity: overlay.morph
        transform: Scale { origin.x: overlay.hubX - field.x; origin.y: overlay.hubY - field.y; xScale: overlay.growth; yScale: overlay.growth }
        objectName: "field"
        width: overlay.fieldWidth
        height: overlay.fieldHeight
        x: panel.x + overlay.inset
        y: overlay.listBelow ? panel.y + overlay.inset : panel.y + panel.height - overlay.inset - height
        radius: overlay.iconTileRadius + 4 * overlay.plateScale
        color: themePalette.base
        border.color: themePalette.highlight
        border.width: 2

        Row {
            id: queryRow
            anchors.left: parent.left
            anchors.leftMargin: (overlay.fieldHeight - overlay.fieldInner) / 2 + overlay.margin
            anchors.verticalCenter: parent.verticalCenter
            height: overlay.fieldInner
            spacing: 6
            // The search glyph (plates, artbook 5.13). Not an IconImage: that
            // one looks the icon up in the theme again with every change of
            // its size, and the hidden field takes a new size with each pie
            // that opens (two thirds of a summon's time).
            ThemeIcon {
                id: glyph
                width: overlay.queryTextSize; height: width
                name: "tt-search"
                color: themePalette.highlight
                anchors.verticalCenter: parent.verticalCenter
            }
            // The keyboard focus, so that input methods (dead keys, Compose,
            // fcitx or ibus) can type into the field (HS-10): what they commit
            // is typed into the query; every key goes to handleKey first, so
            // this never edits on its own. Not drawn.
            TextInput {
                id: imeSink
                objectName: "imeSink"
                width: 0; height: queryText.height
                opacity: 0
                focus: true
                Accessible.ignored: true
                Keys.onPressed: (event) => overlay.handleKey(event)
                onTextChanged: {
                    if (text.length > 0) {
                        const committed = text
                        text = ""
                        overlay.controller.keyPressed(0, committed, 0)
                    }
                }
            }
            // The query and its caret, the caret on the text's end.
            Item {
                id: queryBox
                width: queryText.width + caret.width
                height: parent.height
                Text {
                    id: queryText
                    objectName: "queryText"
                    // A long query keeps its end in sight, left of the hub button,
                    // and the chip keeps its place (HS-05).
                    readonly property real room: field.width - queryRow.anchors.leftMargin - glyph.width - caret.width
                        - (chip.visible ? chip.width + queryRow.spacing : 0) - queryRow.spacing
                        - hubButton.width - hubButton.anchors.rightMargin - overlay.margin
                    width: Math.min(implicitWidth, Math.max(0, room))
                    elide: Text.ElideLeft
                    // What an input method is composing shows after the query.
                    text: overlay.controller.query + imeSink.preeditText
                    color: themePalette.text
                    font.pixelSize: overlay.queryTextSize
                    anchors.verticalCenter: parent.verticalCenter
                    // Ctrl+A selected the whole query (HS-17): the next key replaces it.
                    Rectangle {
                        objectName: "querySelection"
                        z: -1
                        anchors.fill: parent
                        antialiasing: true
                        radius: 3
                        visible: overlay.controller.allSelected
                        color: Qt.alpha(themePalette.highlight, 0.4)
                    }
                }
                Rectangle { // the caret
                    id: caret
                    objectName: "caret"
                    antialiasing: true
                    width: 2; height: overlay.queryTextSize * 1.2
                    color: themePalette.text
                    anchors.verticalCenter: parent.verticalCenter
                    // Right at the end of the drawn text (an elided query fills
                    // the width), with no gap: it was the next item in the row,
                    // the row's spacing after the last letter.
                    x: Math.min(queryText.contentWidth, queryText.width)
                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        running: overlay.controller.active && overlay.motionScale > 0
                        NumberAnimation { to: 0; duration: 500 }
                        NumberAnimation { to: 1; duration: 500 }
                    }
                }
            }
            Rectangle { // the target's chip (rule 2.48); its size is not on the plates (PLACEHOLDER)
                id: chip
                objectName: "chip"
                antialiasing: true
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Searching in %1").arg(overlay.controller.chip)
                Accessible.ignored: !visible // no target, no chip
                visible: overlay.controller.chip.length > 0
                height: overlay.buttonHeight
                width: chipText.implicitWidth + 20 * overlay.plateScale
                radius: height / 2
                color: themePalette.button
                border.color: themePalette.highlight
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: overlay.controller.chip
                    color: themePalette.buttonText
                    font.pixelSize: overlay.subtitleSize
                }
            }
        }

        // The small hub button: back to the pie (rule 2.49), the field's
        // inner height.
        Rectangle {
            id: hubButton
            objectName: "hubButton"
            antialiasing: true
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Back to the pie")
            Accessible.onPressAction: overlay.controller.restore()
            width: overlay.fieldInner; height: overlay.fieldInner; radius: overlay.fieldInner / 2
            anchors.right: parent.right
            anchors.rightMargin: (overlay.fieldHeight - overlay.fieldInner) / 2
            anchors.verticalCenter: parent.verticalCenter
            color: hubMouse.containsMouse ? themePalette.highlight : themePalette.button
            border.color: themePalette.mid
            // The pie's hub, small and dotted (plates): round dots, each
            // anti-aliased, on whole pixels (HS-06: dashes this small were
            // hard square blocks).
            Item {
                id: dots
                anchors.centerIn: parent
                width: Math.round(parent.width * 0.5); height: width
                readonly property real dot: Math.max(2, Math.round(2.5 * overlay.plateScale))
                Repeater {
                    model: 10
                    delegate: Rectangle {
                        required property int index
                        objectName: "hubDot"
                        antialiasing: true
                        width: dots.dot; height: width; radius: width / 2
                        color: themePalette.buttonText
                        x: Math.round(dots.width / 2 + (dots.width - width) / 2 * Math.sin(index * Math.PI / 5) - width / 2)
                        y: Math.round(dots.height / 2 - (dots.height - width) / 2 * Math.cos(index * Math.PI / 5) - width / 2)
                    }
                }
            }
            MouseArea {
                id: hubMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: overlay.controller.restore()
            }
        }
    }

    // Results, grouped by source, in the rest of the panel; they scroll, and
    // the selected row stays in view.
    Flickable {
        id: resultsView
        antialiasing: true
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Results")
        opacity: overlay.morph
        transform: Scale { origin.x: overlay.hubX - resultsView.x; origin.y: overlay.hubY - resultsView.y; xScale: overlay.growth; yScale: overlay.growth }
        objectName: "results"
        width: panel.width - 2 * overlay.inset
        height: Math.max(0, panel.height - field.height - 3 * overlay.inset)
        x: panel.x + overlay.inset
        y: overlay.listBelow ? field.y + field.height + overlay.inset : panel.y + overlay.inset
        contentWidth: width
        contentHeight: layout.total
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        // The list's height and the selected row's top and height, from the
        // model (the same sizes as the delegates; no layout or delegate
        // timing): the selected row is scrolled into view when it changes.
        readonly property var layout: {
            // Indexed: for-of over the controller's lists gives nothing in
            // Qt 6.10.
            let top = 0, selTop = 0, selHeight = 0
            const c = overlay.controller
            const groups = c.groups
            for (let g = 0; g < groups.length; ++g) {
                const rows = groups[g].rows
                for (let i = 0; i < rows.length; ++i) {
                    const r = rows[i]
                    const selected = g === c.selectedGroup && i === c.selectedRow
                    top += r.heading.length > 0 ? overlay.headerHeight : 0
                    const base = r.answer ? overlay.answerRowHeight : r.best ? overlay.bigRowHeight : overlay.rowHeight
                    const h = selected && c.actionsShown ? Math.max(base, overlay.actionsRowHeight) : base
                    if (selected) {
                        selTop = top
                        selHeight = h
                    }
                    top += h
                }
            }
            return { total: top, selTop: selTop, selHeight: selHeight }
        }
        function follow() {
            if (layout.selTop < contentY) {
                contentY = layout.selTop
            } else if (layout.selTop + layout.selHeight > contentY + height) {
                contentY = Math.max(0, layout.selTop + layout.selHeight - height)
            }
            contentY = Math.min(contentY, Math.max(0, layout.total - height))
        }
        onLayoutChanged: follow()
        onHeightChanged: follow()

        Column {
            id: results
            width: resultsView.width
            spacing: 0

            // The groups and their rows are kept by name (each group's title
            // and source, each row's `key`) from one key typed to the next:
            // only a result that is new gets a new row, so one that stays
            // keeps its icon on screen. With the controller's lists as the
            // models, every key made every row anew, and each icon was blank
            // for the few frames it is built after its text.
            readonly property var groups: overlay.controller.groups
            onGroupsChanged: sync()
            Component.onCompleted: sync()
            /// How many rows there are, from the top; all of them once the
            /// list has been still for a moment.
            property int made: 0
            /// How many the list has, and the list.
            property int wanted: 0
            property var list: []
            // A row takes a few milliseconds to make, and a common letter
            // finds forty: in one step they held the program for 80 to 145 ms
            // (the Dell). So the list is made from the top for a few
            // milliseconds in each frame. Not in steps: what stays and what
            // the pie's slices fly to, as far down as can be seen, so nothing
            // on the screen goes or moves for it.
            function sync() {
                list = Array.from(groups, (g) => ({ title: g.title, source: g.source, rows: Array.from(g.rows) }))
                const there = new Set()
                for (let g = 0; g < groupRepeater.count; ++g) {
                    const names = groupRepeater.itemAt(g)?.names
                    for (let i = 0; names && i < names.count; ++i) {
                        there.add(names.get(i).key)
                    }
                }
                let n = 0, top = 0, atOnce = 0
                for (const g of list) {
                    for (const r of g.rows) {
                        const stays = there.has(r.key)
                        const seen = top < resultsView.contentY + resultsView.height
                        if ((seen && (stays || r.sliceId)) || (stays && atOnce === n)) {
                            atOnce = n + 1
                        }
                        ++n
                        top += overlay.rowHeight // at least
                    }
                }
                wanted = n
                show(atOnce)
                grow()
            }
            function grow() {
                const start = Date.now()
                while (made < wanted && Date.now() - start < 4) {
                    addNext()
                }
                if (made < wanted) {
                    more.restart()
                }
            }
            Timer {
                id: more
                interval: 8
                onTriggered: results.grow()
            }
            /// The list's next row, below the ones there are.
            function addNext() {
                let g = 0, i = made
                while (i >= list[g].rows.length) {
                    i -= list[g++].rows.length
                }
                if (g >= groupNames.count) {
                    groupNames.append({ key: list[g].source + "/" + list[g].title })
                    groupRepeater.itemAt(g).modelData = { title: list[g].title, source: list[g].source, rows: [list[g].rows[i]] }
                } else {
                    groupRepeater.itemAt(g).add(list[g].rows[i])
                }
                ++made
            }
            /// Only the list's first `count` rows, in their groups: what stays
            /// is kept, what is new made, the rest goes.
            function show(count) {
                let left = count
                const part = []
                for (const g of list) {
                    if (left <= 0) {
                        break
                    }
                    part.push(left < g.rows.length ? { title: g.title, source: g.source, rows: g.rows.slice(0, left) } : g)
                    left -= g.rows.length
                }
                made = count
                overlay.keep(groupNames, groupRepeater, part, (g) => g.source + "/" + g.title)
                // Rows moved: where the slices fly to is taken again.
                if (overlay.controller.active) {
                    captureTimer.restart()
                }
            }
            ListModel { id: groupNames }
            Repeater {
                id: groupRepeater
                model: groupNames
                delegate: Column {
                    id: group
                    required property int index
                    required property string key
                    property var modelData: ({title: "", source: -1, rows: []})
                    onModelDataChanged: overlay.keep(rowNames, rowRepeater, Array.from(modelData.rows), (r) => r.key)
                    readonly property alias names: rowNames
                    function add(row) {
                        rowNames.append({ key: row.key })
                        rowRepeater.itemAt(rowNames.count - 1).modelData = row
                    }
                    ListModel { id: rowNames }
                    Accessible.role: Accessible.Grouping
                    Accessible.name: modelData.title
                    width: results.width
                    spacing: 0

                    Repeater {
                        id: rowRepeater
                        model: rowNames
                        delegate: Column {
                          id: entry
                          required property int index
                          required property string key
                          property var modelData: overlay.blankRow
                          width: results.width
                          Text {
                              Accessible.role: Accessible.Heading
                              Accessible.name: text
                              Accessible.ignored: !visible // only a group's first row has one
                              visible: text.length > 0
                              width: parent.width
                              height: overlay.headerHeight
                              verticalAlignment: Text.AlignVCenter
                              text: entry.modelData.heading
                              elide: Text.ElideRight
                              color: themePalette.placeholderText
                              font.pixelSize: overlay.subtitleSize * 0.85
                              font.bold: true
                              font.capitalization: Font.AllUppercase
                              font.letterSpacing: 1.5 * overlay.plateScale
                              leftPadding: overlay.margin
                          }
                          Rectangle {
                            id: row
                            objectName: "resultRow"
                            antialiasing: true
                            Accessible.role: Accessible.ListItem
                            Accessible.name: modelData.text
                            Accessible.description: modelData.subtext
                            Accessible.selectable: true
                            Accessible.selected: selected
                            Accessible.focusable: false
                            readonly property var modelData: entry.modelData
                            onModelDataChanged: if (modelData.sliceId) overlay.registerRow(modelData.sliceId, tile, label)
                            readonly property int index: entry.index
                            // The selection lives in the controller, not in the
                            // rows: moving it rebuilds no delegate (HS-03).
                            readonly property bool selected: group.index === overlay.controller.selectedGroup && index === overlay.controller.selectedRow
                            readonly property bool actionsShown: selected && overlay.controller.actionsShown
                            readonly property int actionIndex: selected ? overlay.controller.actionIndex : -1
                            width: results.width
                            readonly property real baseHeight: modelData.answer ? overlay.answerRowHeight : modelData.best ? overlay.bigRowHeight : overlay.rowHeight
                            height: actionsShown ? Math.max(baseHeight, overlay.actionsRowHeight) : baseHeight
                            radius: overlay.cornerRadius
                            // The selected row in the accent color, like an aimed
                            // slice: the best match until the selection moves
                            // (rule 2.46), then the row Enter runs, so one row
                            // only is ever lit (LW-26).
                            color: selected ? Qt.alpha(themePalette.highlight, overlay.aim) : "transparent"
                            // The row under the pointer, before a click (HS-09).
                            border.color: themePalette.highlight
                            border.width: rowMouse.containsMouse && !selected && modelData.enabled ? 2 : 0
                            opacity: modelData.enabled ? 1 : 0.4

                            // The icon tile.
                            Rectangle {
                                id: tile
                                antialiasing: true
                                Accessible.ignored: true
                                x: overlay.margin
                                y: Math.round((row.baseHeight - height) / 2)
                                width: overlay.iconTile; height: overlay.iconTile
                                radius: overlay.iconTileRadius
                                color: themePalette.button
                                // Looking an icon up in the theme is the dearest part of a
                                // row (about 85% of building the list): a row's icon is built
                                // a few frames after its text, one row after the other, so the
                                // first key and each key after it stay quick. The slices' rows
                                // (the ones the pie's icons fly to) have theirs at once.
                                Loader {
                                    id: iconLoader
                                    property bool ready: !!row.modelData.sliceId
                                    anchors.centerIn: parent
                                    width: parent.width * 0.7; height: width
                                    active: ready
                                    sourceComponent: Component {
                                        // An app in the theme's own icon where it has one
                                        // (Ember's app icons), else the icon it came with.
                                        ThemeIcon {
                                            objectName: "resultIcon"
                                            name: row.modelData.icon
                                            color: themePalette.buttonText
                                        }
                                    }
                                    Timer {
                                        running: !iconLoader.ready
                                        interval: 24 + 16 * (group.index * 3 + entry.index)
                                        onTriggered: iconLoader.ready = true
                                    }
                                }
                            }
                            Column {
                                x: tile.x + tile.width + overlay.margin
                                width: parent.width - x - overlay.margin - shortcut.width
                                y: Math.round((row.baseHeight - height) / 2)
                                Text {
                                    id: label
                                    width: parent.width
                                    text: row.modelData.text
                                    elide: Text.ElideRight
                                    color: row.selected ? Qt.tint(themePalette.windowText, Qt.alpha(themePalette.highlightedText, overlay.aim)) : themePalette.windowText
                                    font.pixelSize: row.modelData.answer ? overlay.answerSize : overlay.titleSize
                                    // An answer in Plasma's fixed-width font (Ember: IBM Plex Mono;
                                    // the maintainer, 2026-12-26), at this weight.
                                    font.family: row.modelData.answer ? SystemFonts.fixed.family : Qt.application.font.family
                                    font.weight: 600
                                }
                                Text {
                                    width: parent.width
                                    visible: text.length > 0
                                    text: row.modelData.subtext
                                    elide: Text.ElideRight
                                    color: row.selected ? Qt.tint(themePalette.placeholderText, Qt.alpha(themePalette.highlightedText, overlay.aim)) : themePalette.placeholderText
                                    font.pixelSize: overlay.subtitleSize
                                }
                            }
                            // A slice's quick-select, shown with it (plate p. 58).
                            Text {
                                id: shortcut
                                anchors.right: parent.right
                                anchors.rightMargin: overlay.margin
                                y: Math.round((row.baseHeight - height) / 2)
                                text: row.modelData.shortcut
                                color: row.selected ? Qt.tint(themePalette.placeholderText, Qt.alpha(themePalette.highlightedText, overlay.aim)) : themePalette.placeholderText
                                font.pixelSize: overlay.subtitleSize
                            }
                            // Its actions, a row of buttons (rule 2.46): built only for the
                            // selected row, not for every row on every key.
                            Loader {
                                active: row.actionsShown
                                x: overlay.margin; y: row.height - overlay.gap - overlay.buttonHeight
                                sourceComponent: Component {
                                  Row {
                                spacing: 6
                                  Repeater {
                                      model: row.modelData.actions
                                      delegate: Rectangle {
                                          antialiasing: true
                                          required property string modelData
                                          required property int index
                                          Accessible.role: Accessible.Button
                                          Accessible.name: modelData
                                          Accessible.onPressAction: overlay.controller.runAction(index)
                                          height: overlay.buttonHeight
                                          width: actionRow.width + 20 * overlay.plateScale
                                          radius: overlay.iconTileRadius
                                          color: index === row.actionIndex ? themePalette.highlight : themePalette.button
                                          border.color: themePalette.mid
                                          Row {
                                              id: actionRow
                                              anchors.centerIn: parent
                                              spacing: 6 * overlay.plateScale
                                              readonly property color ink: parent.index === row.actionIndex ? themePalette.highlightedText : themePalette.buttonText
                                              ControlsImpl.IconImage {
                                                  width: name.length > 0 ? overlay.subtitleSize : 0; height: overlay.subtitleSize
                                                  name: row.modelData.actionIcons[actionRow.parent.index] || ""
                                                  color: actionRow.ink
                                                  sourceSize: Qt.size(overlay.subtitleSize, overlay.subtitleSize)
                                                  smooth: true
                                                  mipmap: true // drawn scaled while the panel grows
                                              }
                                              Text {
                                                  text: actionRow.parent.modelData
                                                  font.pixelSize: overlay.subtitleSize
                                                  color: actionRow.ink
                                              }
                                          }
                                          MouseArea { // a click runs that action
                                              anchors.fill: parent
                                              onClicked: overlay.controller.runAction(parent.index)
                                          }
                                      }
                                  }
                              }
                                }
                            }
                            HoldArea {
                                id: rowMouse
                                anchors.fill: parent
                                holdMs: overlay.pressHoldMs
                                holdDistance: overlay.pressHoldDistance
                                severalFingers: fingers.several
                                enabled: row.modelData.enabled
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                // A right-click or a press and hold (the context
                                // trigger, rule 2.17): an app's row opens its
                                // app-icon pie where it was.
                                function appContext(x, y) {
                                    const p = mapToItem(overlay, x, y)
                                    overlay.controller.requestAppContext(group.index, row.index, p.x, p.y)
                                }
                                onTapped: (mouse) => {
                                    if (mouse.button === Qt.RightButton) {
                                        appContext(mouse.x, mouse.y)
                                    } else {
                                        overlay.controller.activate(group.index, row.index)
                                    }
                                }
                                onHeld: (x, y) => appContext(x, y)
                            }
                          }
                        }
                    }
                }
            }
        }
    }

    // The pie's slices, each icon and label flying to its row; a slice with
    // no row drifts into the field and fades.
    //
    // The copies that fly are kept from one pie to the next and only told
    // what they show: making one is dear (looking its icon up takes several
    // milliseconds), and the level changes with every summon and every step
    // of the aim. They are brought up to date one at a time while the pie is
    // at rest, all at once when the search starts before that, so the first
    // letter finds them there. A level whose slices the pie does not draw, a
    // list, a reel or a control in the pie's place (PieController.List, Reel
    // and Control: 3 to 5), has none: All apps is a reel of hundreds.
    readonly property bool flying: controller.active || morph > 0
    /// The slices the copies are to show: those of the last ring.
    property var flySlices: []
    /// How many copies, from the first, show them already.
    property int flyReady: 0
    function takeLevel(level) {
        if (!level || !level.slices || (level.form >= 3 && level.form <= 5)) {
            // Nothing to fly from here; the copies wait for the next ring.
            flyRest.stop()
            if (flying && level) {
                flySlices = []
                flyReady = 0
            }
            return
        }
        flySlices = Array.from(level.slices)
        flyReady = 0
        if (flying) {
            bringCopies()
        } else {
            flyRest.next()
        }
    }
    /// Brings the copies up to date, `most` of them at a time (default: all).
    function bringCopies(most) {
        const until = most ? Math.min(flySlices.length, flyReady + most) : flySlices.length
        for (; flyReady < until; ++flyReady) {
            if (flyReady >= pool.count) {
                pool.append({ place: flyReady }) // (a count as the model would make them all anew)
            }
            copies.itemAt(flyReady).show(flySlices[flyReady])
        }
        return flyReady >= flySlices.length
    }
    /// For a host that knows a ring before it opens (tick-tock-home's
    /// warm-up at login): its copies now, while nobody waits.
    function prepare(level) {
        takeLevel(level)
        flyRest.stop()
        bringCopies()
    }
    onPieLevelChanged: takeLevel(pieLevel)
    onFlyingChanged: if (flying) { takeLevel(pieLevel) }
    Timer {
        id: flyRest
        // At rest: no change for a moment; then a copy every few frames.
        function next() { interval = 250; restart() }
        onTriggered: {
            if (!overlay.bringCopies(1)) {
                interval = 40
                restart()
            }
        }
    }
    ListModel { id: pool }
    Repeater {
        id: copies
        objectName: "flyingSlices"
        model: pool
        delegate: Item {
            id: fly
            antialiasing: true
            required property int index
            /// The slice shown: {id, label, icon, iconX, iconY, iconSize, back, enabled}.
            property var modelData: ({id: "", label: "", icon: "", iconX: 0, iconY: 0, iconSize: 0})
            function show(slice) {
                const old = modelData
                if (["id", "label", "icon", "iconX", "iconY", "iconSize", "back", "enabled"].some((k) => old[k] !== slice[k])) {
                    modelData = slice
                }
            }
            objectName: "flyingSlice"
            readonly property var t: overlay.flyTargets[modelData.id]
            readonly property real e: overlay.morph
            // the pie draws its icon inside the slice's icon box
            readonly property real iconStart: (modelData.iconSize > 0 ? modelData.iconSize : 40) * 0.62
            visible: index < overlay.flySlices.length && !modelData.back && e > 0 && e < 1
            // a dimmed slice (Music) stays dimmed in flight
            opacity: (modelData.enabled === false ? 0.4 : 1) * (t ? (e < 0.85 ? 1 : (1 - e) / 0.15) : Math.max(0, 1 - e * 2.5))
            ThemeIcon {
                // Painted once at 64 px and scaled on its way.
                readonly property real size: fly.t ? fly.iconStart + (fly.t.iw - fly.iconStart) * fly.e : fly.iconStart * (1 - 0.5 * fly.e)
                width: 64; height: 64; scale: size / 64
                x: (fly.t ? fly.modelData.iconX + (fly.t.ix - fly.modelData.iconX) * fly.e : fly.modelData.iconX + (overlay.hubX - fly.modelData.iconX) * fly.e) - 32
                y: (fly.t ? fly.modelData.iconY + (fly.t.iy - fly.modelData.iconY) * fly.e : fly.modelData.iconY + (overlay.hubY - fly.modelData.iconY) * fly.e) - 32
                name: fly.modelData.icon
                color: themePalette.text
            }
            Text {
                text: fly.modelData.label
                color: themePalette.text
                font.pixelSize: 11 + (overlay.titleSize - 11) * fly.e
                font.weight: 600
                opacity: fly.t ? fly.e : 0 // the pie names only the aimed slice
                readonly property real sx: fly.modelData.iconX - width / 2
                readonly property real sy: fly.modelData.iconY + fly.iconStart / 2 + 2
                x: sx + ((fly.t ? fly.t.tx : overlay.hubX - width / 2) - sx) * fly.e
                y: sy + ((fly.t ? fly.t.ty - height / 2 : overlay.hubY) - sy) * fly.e
            }
        }
    }

    // A second finger ends a press on a result (HoldArea.qml).
    Fingers { id: fingers }
}
