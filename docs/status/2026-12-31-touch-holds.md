# A result's press and hold is the shared one (2026-12-31, branch `feat/touch-holds`)

An app's result opens its app-icon pie by a right-click or a press and hold (rule 2.17). The hold was Qt's own: 800 ms, with no limit on how far the press moves. It is now the gesture vocabulary's (tick-tock-shell `docs/design/gesture-vocabulary.md`): 500 ms within 12 px, for a finger, a pen and the mouse's button alike.

- **`HoldArea.qml`:** a MouseArea that gives one result for a press, `tapped` or `held`, or neither. The events' own times decide, so a busy computer neither turns a quick tap into a hold nor loses a hold whose lift came before the timer. A second finger (`Fingers.qml`) or a lost touch gives neither. The same two files are in tick-tock-windows, tick-tock-notifications and tick-tock-shell.
- **The numbers** are `SearchOverlay`'s `pressHoldMs` and `pressHoldDistance`. Home sets them from tick-tock-input's `GestureValues`; this module still does not need that one, and has the same numbers of its own.
- **With the mouse:** the pie comes after 500 ms instead of 800 ms, where the press went down, and no longer once the press has moved more than 12 px. Clicks, the right-click and the keys are as they were.
- **Pinch to zoom the list (rule 1.15) is not here:** the search list has no zoom by wheel or keys that a pinch could use.
- **Test:** renderer `pressAndHold`, by finger and by mouse.

Open points: a press that moved more than 12 px and is let go on the same row still runs the result, as in any MouseArea; the vocabulary does not say. A finger's drag still scrolls the list from Qt's 10 px on, which ends the press. The two files could live in tick-tock-input instead of in four repositories.

Interface needs: tick-tock-input with `GestureValues` (matrix format 16) for the values to follow it. Not needed to build or to pass the tests.
