// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PLACEHOLDER LOOK (milestone M3). The search overlay in the system palette,
// so it can be seen and tested; the default look belongs to tick-tock-themes
// (rules 1.17 to 1.19). Do not design here.
//
// What the artbook fixes (rules 2.44 to 2.49, plates pp. 58 to 62): the field
// sits where the hub was; a context pie's target is a chip after the query;
// results are grouped by source; the best match is on top in the accent color,
// like an aimed slice; a result's actions are a row of buttons; a small hub
// button at the end of the field brings back the pie. Sizes are placeholders,
// and the swap's timing (120 ms) is the motion studies' guess ("Typing
// searches").

import QtQuick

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

    SystemPalette { id: palette; colorGroup: SystemPalette.Active }

    focus: controller.active
    Keys.onPressed: (event) => {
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

    readonly property real fieldWidth: 320 // PLACEHOLDER
    readonly property real fieldHeight: 40 // PLACEHOLDER
    readonly property real rowHeight: 34 // PLACEHOLDER

    // The field, where the hub was (rule 2.44).
    Rectangle {
        id: field
        width: overlay.fieldWidth
        height: overlay.fieldHeight
        x: Math.max(0, Math.min(overlay.width - width, overlay.hubX - width / 2))
        y: Math.max(0, Math.min(overlay.height - height, overlay.hubY - height / 2))
        radius: height / 2
        color: palette.base
        border.color: palette.highlight
        border.width: 2

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            Text {
                id: queryText
                text: overlay.controller.query
                color: palette.text
                font.pixelSize: 16
                anchors.verticalCenter: parent.verticalCenter
            }
            Rectangle { // the caret
                width: 2; height: 20
                color: palette.text
                anchors.verticalCenter: parent.verticalCenter
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    running: overlay.controller.active && overlay.motionScale > 0
                    NumberAnimation { to: 0; duration: 500 }
                    NumberAnimation { to: 1; duration: 500 }
                }
            }
            Rectangle { // the target's chip (rule 2.48)
                visible: overlay.controller.chip.length > 0
                height: 24
                width: chipText.implicitWidth + 16
                radius: 12
                color: palette.button
                border.color: palette.mid
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: overlay.controller.chip
                    color: palette.buttonText
                    font.pixelSize: 12
                }
            }
        }

        // The small hub button: back to the pie (rule 2.49).
        Rectangle {
            width: 28; height: 28; radius: 14
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            color: hubMouse.containsMouse ? palette.highlight : palette.button
            border.color: palette.mid
            MouseArea {
                id: hubMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: overlay.controller.restore()
            }
        }
    }

    // Results, grouped by source, below the field.
    Column {
        id: results
        width: overlay.fieldWidth + 60
        x: Math.max(0, Math.min(overlay.width - width, overlay.hubX - width / 2))
        y: Math.min(field.y + field.height + 8, Math.max(0, overlay.height - height))
        spacing: 6

        Repeater {
            model: overlay.controller.groups
            delegate: Column {
                id: group
                required property var modelData
                required property int index
                width: results.width
                spacing: 2

                Text {
                    text: group.modelData.title
                    color: palette.placeholderText
                    font.pixelSize: 11
                    font.bold: true
                    leftPadding: 12
                }
                Repeater {
                    model: group.modelData.rows
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        required property int index
                        width: results.width
                        height: overlay.rowHeight + (modelData.actionsShown ? 30 : 0)
                        radius: 8
                        // The best match in the accent color, like an aimed slice (rule 2.46).
                        color: modelData.best ? palette.highlight : palette.window
                        border.color: modelData.selected ? palette.text : palette.mid
                        border.width: modelData.selected ? 2 : 1
                        opacity: modelData.enabled ? 1 : 0.4

                        Text {
                            id: label
                            x: 12; y: 4
                            width: parent.width - 24 - shortcut.width
                            text: row.modelData.text
                            elide: Text.ElideRight
                            color: row.modelData.best ? palette.highlightedText : palette.windowText
                            font.pixelSize: 13
                        }
                        Text {
                            x: 12
                            anchors.top: label.bottom
                            width: label.width
                            text: row.modelData.subtext
                            elide: Text.ElideRight
                            color: row.modelData.best ? palette.highlightedText : palette.placeholderText
                            font.pixelSize: 10
                        }
                        // A slice's quick-select, shown with it (plate p. 58).
                        Text {
                            id: shortcut
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            y: 9
                            text: row.modelData.shortcut
                            color: row.modelData.best ? palette.highlightedText : palette.placeholderText
                            font.pixelSize: 11
                        }
                        // Its actions, a row of buttons (rule 2.46).
                        Row {
                            visible: row.modelData.actionsShown
                            x: 12; y: overlay.rowHeight
                            spacing: 6
                            Repeater {
                                model: row.modelData.actions
                                delegate: Rectangle {
                                    required property string modelData
                                    required property int index
                                    height: 24
                                    width: actionText.implicitWidth + 16
                                    radius: 6
                                    color: index === row.modelData.actionIndex ? palette.highlight : palette.button
                                    border.color: palette.mid
                                    Text {
                                        id: actionText
                                        anchors.centerIn: parent
                                        text: parent.modelData
                                        font.pixelSize: 11
                                        color: parent.index === row.modelData.actionIndex ? palette.highlightedText : palette.buttonText
                                    }
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: row.modelData.enabled
                            onClicked: overlay.controller.activate(group.index, row.index)
                        }
                    }
                }
            }
        }
    }
}
