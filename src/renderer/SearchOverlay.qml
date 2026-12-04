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
// Sizes are the search plates' (artbook 5.13, approved 2026-11-30), in px at
// 1080p: width 680; field 64 high with a 48 px inner part; corner radius 22;
// rows 34 for a group heading, 58 normal, 92 big (the best match:
// interpretation), 112 with its actions; icon tile 38 at radius 10; query
// text 26, title 19 at weight 600, subtitle 14. On a screen less than 1080
// logical px high they shrink with its height, to no less than 0.8 of the
// plates (plateScale): PLACEHOLDER kept by the maintainer's decision of
// 2026-12-01 until the artbook draws a small-screen plate;
// the results stay in the room beside the field and scroll with the
// selection. Qt scales logical px on high-density screens.
//
// What the artbook fixes (rules 2.44 to 2.49, plates pp. 58 to 62): the field
// sits where the hub was; a context pie's target is a chip after the query;
// results are grouped by source; the best match is on top in the accent color,
// like an aimed slice; a result's actions are a row of buttons; a small hub
// button at the end of the field brings back the pie. Sizes are placeholders,
// and the swap's timing (120 ms) is the motion studies' guess ("Typing
// searches").

import QtQuick
import QtQuick.Controls.impl as ControlsImpl
import org.ticktock.themes

Item {
    id: overlay

    required property SearchController controller
    /// Where the replaced pie's hub was, in this item's coordinates.
    property real hubX: width / 2
    property real hubY: height / 2
    /// Effects speed, as PieView's: 0 turns animation off.
    property real motionScale: 1

    /// A key the overlay does not handle: a Ctrl, Alt or Meta combination,
    /// which still selects the pie's slices (rule 2.44).
    signal quickSelect(string combination)

    visible: opacity > 0
    opacity: controller.active ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 120 * overlay.motionScale } }

    ThemePalette { id: themePalette }

    focus: controller.active
    Keys.onPressed: (event) => {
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

    // The search plates (artbook 5.13), drawn at 1080p; smaller on a lower
    // screen (PLACEHOLDER kept until a small-screen plate, see above).
    readonly property real plateScale: height > 0 ? Math.max(0.8, Math.min(1, height / 1080)) : 1
    readonly property real fieldWidth: 680 * plateScale
    readonly property real fieldHeight: 64 * plateScale
    readonly property real fieldInner: 48 * plateScale
    readonly property real cornerRadius: 22 * plateScale
    readonly property real headerHeight: 34 * plateScale
    readonly property real rowHeight: 58 * plateScale
    readonly property real bigRowHeight: 92 * plateScale
    readonly property real actionsRowHeight: 112 * plateScale
    readonly property real iconTile: 38 * plateScale
    readonly property real iconTileRadius: 10 * plateScale
    readonly property real queryTextSize: 26 * plateScale
    readonly property real titleSize: 19 * plateScale
    readonly property real subtitleSize: 14 * plateScale
    // Not on the plates (PLACEHOLDER): buttons and the chip, the gap between
    // field and results, and the inner margins.
    readonly property real buttonHeight: 32 * plateScale
    readonly property real gap: 8 * plateScale
    readonly property real margin: 12 * plateScale

    // The field's middle, where the keyboard's app-icon pie opens.
    readonly property point fieldCenter: Qt.point(field.x + field.width / 2, field.y + field.height / 2)

    // The field, where the hub was (rule 2.44).
    Rectangle {
        id: field
        objectName: "field"
        width: overlay.fieldWidth
        height: overlay.fieldHeight
        x: Math.max(0, Math.min(overlay.width - width, overlay.hubX - width / 2))
        y: Math.max(0, Math.min(overlay.height - height, overlay.hubY - height / 2))
        radius: overlay.cornerRadius
        color: themePalette.base
        border.color: themePalette.highlight
        border.width: 2

        Row {
            anchors.left: parent.left
            anchors.leftMargin: (overlay.fieldHeight - overlay.fieldInner) / 2 + overlay.margin
            anchors.verticalCenter: parent.verticalCenter
            height: overlay.fieldInner
            spacing: 6
            ControlsImpl.IconImage { // the search glyph (plates, artbook 5.13)
                width: overlay.queryTextSize; height: width
                name: "tt-search"
                color: themePalette.highlight
                sourceSize: Qt.size(width, height)
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: queryText
                text: overlay.controller.query
                color: themePalette.text
                font.pixelSize: overlay.queryTextSize
                anchors.verticalCenter: parent.verticalCenter
            }
            Rectangle { // the caret
                width: 2; height: overlay.queryTextSize * 1.2
                color: themePalette.text
                anchors.verticalCenter: parent.verticalCenter
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    running: overlay.controller.active && overlay.motionScale > 0
                    NumberAnimation { to: 0; duration: 500 }
                    NumberAnimation { to: 1; duration: 500 }
                }
            }
            Rectangle { // the target's chip (rule 2.48); its size is not on the plates (PLACEHOLDER)
                visible: overlay.controller.chip.length > 0
                height: overlay.buttonHeight
                width: chipText.implicitWidth + 20 * overlay.plateScale
                radius: height / 2
                color: themePalette.button
                border.color: themePalette.mid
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
            width: overlay.fieldInner; height: overlay.fieldInner; radius: overlay.fieldInner / 2
            anchors.right: parent.right
            anchors.rightMargin: (overlay.fieldHeight - overlay.fieldInner) / 2
            anchors.verticalCenter: parent.verticalCenter
            color: hubMouse.containsMouse ? themePalette.highlight : themePalette.button
            border.color: themePalette.mid
            Rectangle { // the pie's hub, small (plates, artbook 5.13)
                anchors.centerIn: parent
                width: parent.width * 0.45; height: width; radius: width / 2
                color: "transparent"
                border.color: themePalette.buttonText
                border.width: 2
            }
            MouseArea {
                id: hubMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: overlay.controller.restore()
            }
        }
    }

    // The one plate the results sit on (plates, artbook 5.13).
    Rectangle {
        visible: resultsView.height > 0
        anchors.fill: resultsView
        radius: overlay.cornerRadius
        color: themePalette.window
        border.color: themePalette.mid
    }

    // Results, grouped by source, below the field, or above it when there is
    // more room there (the pie near the screen's bottom). Never taller than
    // that room: they scroll, and the selected row stays in view.
    Flickable {
        id: resultsView
        objectName: "results"
        readonly property real roomBelow: overlay.height - (field.y + field.height) - 2 * overlay.gap
        readonly property real roomAbove: field.y - 2 * overlay.gap
        readonly property bool below: roomBelow >= Math.min(layout.total, roomAbove)
        width: overlay.fieldWidth
        height: Math.max(0, Math.min(layout.total, below ? roomBelow : roomAbove))
        x: field.x
        y: below ? field.y + field.height + overlay.gap : field.y - overlay.gap - height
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
            const groups = overlay.controller.groups
            for (let g = 0; g < groups.length; ++g) {
                top += overlay.headerHeight
                const rows = groups[g].rows
                for (let i = 0; i < rows.length; ++i) {
                    const r = rows[i]
                    const base = r.best ? overlay.bigRowHeight : overlay.rowHeight
                    const h = r.actionsShown ? Math.max(base, overlay.actionsRowHeight) : base
                    if (r.selected) {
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
            width: overlay.fieldWidth
            spacing: 0

            Repeater {
                model: overlay.controller.groups
                delegate: Column {
                    id: group
                    required property var modelData
                    required property int index
                    width: results.width
                    spacing: 0

                    Text {
                        width: results.width
                        height: overlay.headerHeight
                        verticalAlignment: Text.AlignVCenter
                        text: group.modelData.title
                        color: themePalette.placeholderText
                        font.pixelSize: overlay.subtitleSize
                        font.bold: true
                        leftPadding: overlay.margin
                    }
                    Repeater {
                        model: group.modelData.rows
                        delegate: Rectangle {
                            id: row
                            required property var modelData
                            required property int index
                            width: results.width
                            readonly property real baseHeight: modelData.best ? overlay.bigRowHeight : overlay.rowHeight
                            height: modelData.actionsShown ? Math.max(baseHeight, overlay.actionsRowHeight) : baseHeight
                            radius: overlay.cornerRadius
                            // The best match in the accent color, like an aimed slice (rule 2.46).
                            color: modelData.best ? themePalette.highlight : "transparent"
                            border.color: themePalette.text
                            border.width: modelData.selected && !modelData.best ? 2 : 0
                            opacity: modelData.enabled ? 1 : 0.4

                            // The icon tile.
                            Rectangle {
                                id: tile
                                x: overlay.margin
                                y: (row.baseHeight - height) / 2
                                width: overlay.iconTile; height: overlay.iconTile
                                radius: overlay.iconTileRadius
                                color: themePalette.button
                                ControlsImpl.IconImage {
                                    anchors.centerIn: parent
                                    width: parent.width * 0.7; height: width
                                    name: row.modelData.icon
                                    sourceSize: Qt.size(width, height)
                                }
                            }
                            Column {
                                x: tile.x + tile.width + overlay.margin
                                width: parent.width - x - overlay.margin - shortcut.width
                                y: (row.baseHeight - height) / 2
                                Text {
                                    id: label
                                    width: parent.width
                                    text: row.modelData.text
                                    elide: Text.ElideRight
                                    color: row.modelData.best ? themePalette.highlightedText : themePalette.windowText
                                    font.pixelSize: overlay.titleSize
                                    font.weight: 600
                                }
                                Text {
                                    width: parent.width
                                    visible: text.length > 0
                                    text: row.modelData.subtext
                                    elide: Text.ElideRight
                                    color: row.modelData.best ? themePalette.highlightedText : themePalette.placeholderText
                                    font.pixelSize: overlay.subtitleSize
                                }
                            }
                            // A slice's quick-select, shown with it (plate p. 58).
                            Text {
                                id: shortcut
                                anchors.right: parent.right
                                anchors.rightMargin: overlay.margin
                                y: (row.baseHeight - height) / 2
                                text: row.modelData.shortcut
                                color: row.modelData.best ? themePalette.highlightedText : themePalette.placeholderText
                                font.pixelSize: overlay.subtitleSize
                            }
                            // Its actions, a row of buttons (rule 2.46).
                            Row {
                                visible: row.modelData.actionsShown
                                x: overlay.margin; y: row.height - overlay.gap - overlay.buttonHeight
                                spacing: 6
                                Repeater {
                                    model: row.modelData.actions
                                    delegate: Rectangle {
                                        required property string modelData
                                        required property int index
                                        height: overlay.buttonHeight
                                        width: actionText.implicitWidth + 20 * overlay.plateScale
                                        radius: overlay.iconTileRadius
                                        color: index === row.modelData.actionIndex ? themePalette.highlight : themePalette.button
                                        border.color: themePalette.mid
                                        Text {
                                            id: actionText
                                            anchors.centerIn: parent
                                            text: parent.modelData
                                            font.pixelSize: overlay.subtitleSize
                                            color: parent.index === row.modelData.actionIndex ? themePalette.highlightedText : themePalette.buttonText
                                        }
                                    }
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: row.modelData.enabled
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                // A right-click or a press and hold (the context
                                // trigger, rule 2.17): an app's row opens its
                                // app-icon pie where it was.
                                function appContext(mouse) {
                                    const p = mapToItem(overlay, mouse.x, mouse.y)
                                    overlay.controller.requestAppContext(group.index, row.index, p.x, p.y)
                                }
                                onClicked: (mouse) => {
                                    if (mouse.button === Qt.RightButton) {
                                        appContext(mouse)
                                    } else {
                                        overlay.controller.activate(group.index, row.index)
                                    }
                                }
                                onPressAndHold: (mouse) => appContext(mouse)
                            }
                        }
                    }
                }
            }
        }
    }
}
