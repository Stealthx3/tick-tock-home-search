// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A MouseArea with the shared press and hold (the gesture vocabulary,
// tick-tock-shell docs/design/gesture-vocabulary.md), the same for a mouse
// button, a pen and a finger. Use `tapped` and `held` instead of onClicked and
// onPressAndHold: one press gives one of them, or neither.
//
//  - Moved past `holdDistance`, a press can no longer be a hold; let go inside
//    the area it is still a click, as in any MouseArea.
//  - The events' own times decide, not when the timer runs: on a busy computer
//    a quick tap's release may be waiting behind the timer, and a hold's may
//    come before it.
//  - A second finger (Fingers.qml), or a press that is lost, ends it with
//    neither. `lost` says so where it was held already.
//
// The same file is in tick-tock-windows, tick-tock-home-search,
// tick-tock-notifications and tick-tock-shell.
import QtQuick

MouseArea {
    id: area

    /// The shared values: `press-hold` of tick-tock-input's GestureValues. The
    /// numbers here are for when those cannot be read.
    property int holdMs: 500
    property real holdDistance: 12
    /// More than one finger is on the surface.
    property bool severalFingers: false

    signal tapped(var mouse)
    /// Where the press went down, and with which button.
    signal held(real x, real y, int button)
    signal lost()

    /// Held, and not let go yet.
    readonly property bool holding: stage === HoldArea.Held && pressed

    enum Stage { None, Pressed, Strayed, Held, Ended }
    property int stage: HoldArea.None
    property point down
    property int downButton: Qt.NoButton
    property real downAt: 0

    function hold() {
        if (stage !== HoldArea.Pressed)
            return;
        stage = HoldArea.Held;
        held(down.x, down.y, downButton);
    }
    function end() {
        const wasHeld = stage === HoldArea.Held;
        stage = HoldArea.Ended;
        if (wasHeld)
            lost();
    }

    pressAndHoldInterval: holdMs
    onPressed: mouse => {
        down = Qt.point(mouse.x, mouse.y);
        downButton = mouse.button;
        downAt = Date.now();
        stage = severalFingers ? HoldArea.Ended : HoldArea.Pressed;
        times.heldFor = -1;
    }
    onPositionChanged: mouse => {
        if (stage === HoldArea.Pressed && Math.hypot(mouse.x - down.x, mouse.y - down.y) > holdDistance)
            stage = HoldArea.Strayed;
    }
    onPressAndHold: mouse => {
        mouse.accepted = false; // whether a click follows is decided below
        if (Date.now() - downAt < holdMs + 50)
            hold();
        else
            late.restart();
    }
    onReleased: {
        // Held by the events' times, and the timer has not come yet.
        if (stage === HoldArea.Pressed && times.heldFor >= holdMs)
            hold();
    }
    onClicked: mouse => {
        if (stage === HoldArea.Pressed || stage === HoldArea.Strayed)
            tapped(mouse);
    }
    onCanceled: end()
    onSeveralFingersChanged: if (severalFingers && pressed) end()

    // For a hold's timer that came late, from a busy computer: once more round
    // the event loop, so that what had already come goes first. Only then: this
    // one waits for the next frame.
    Timer {
        id: late
        interval: 1
        onTriggered: if (area.pressed) area.hold()
    }
    // It only looks on, and hears of a release before the area does.
    TapHandler {
        id: times
        /// How long the press was, by the events' own times.
        property real heldFor: -1
        acceptedButtons: area.acceptedButtons
        gesturePolicy: TapHandler.DragThreshold
        dragThreshold: Math.ceil(area.holdDistance) + 1
        longPressThreshold: 1e6 // never its own
        onTapped: point => heldFor = Math.round(point.timeHeld * 1000)
    }
}
