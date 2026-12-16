# 2026-12-16: the Music slice (in review, branch `music-slice`)

**Asked** (the maintainer, through integration): Music opens the music control; with no player open it starts the default music app; with no such app it is dimmed. "If the app fails to start, the pie stays open and the hub says so." It changes live, also under an open pie.

**Done.**

| State | The slice | The hub's line |
|---|---|---|
| a player is open | the music control (tick-tock-controls) | |
| none, with a default music app | starts it; the pie closes once it has started, or stays and says "Elisa did not start" | "Open Elisa" |
| no app plays audio | dimmed | "No music app installed" |

The real app in a nested session at scale 1.25: [the three states and the control](../readme/music-slice.png).

- **Live:** a player that opens or goes, or another default app, changes that one slice of the open pie (the engine's `setItem`). The pie, its zoom and its aim stay. The control itself goes back to the pie when the last player goes.
- **Keys:** Tab, Space and Ctrl+Enter go on to the open control.
- **The search** finds Music in each state; choosing the control opens it in the pie.
- **The player source** is in `Media.qml`, loaded only where the controls have a music control.
- **Other hosts of the home fan** (`Menu()` and `Activate()`; The Timepiece): they have no player source, and nothing there would end an action that stays. Music is a plain action for them: the open player's window, or the default app (`menuForOthers()`).
- New test hook: the D-Bus property `Music`.

**Tests.**
- `core.homemenu`, `core.search`.
- `e2e.music` (new): each state, an app that can't start, a player opening and going under the open pie, every key, the search.
- `e2e.home-search` now brings its own default music app, so Music is the same on every machine.

**Needs** tick-tock-pie-engine#127 and tick-tock-controls#93, both merged.

**Open.**
- **The Timepiece's fan:** it would need a `mediaSource` for its own `ControlHost` to show the control there. Until then its Music asks for the player's window, which KWin may only mark as wanting attention: the click was on The Timepiece, not on this app.
- The words "… did not start" are placeholders.
- The hub cuts "No music app installed" short ("No music app i…").
