# 2026-12-16: the Music slice (in progress, branch `music-slice`)

**Asked** (the maintainer, through integration): Music opens the music control; with no player open it starts the default music app; with no such app it is dimmed. It changes live, also under an open pie.

**Done:** `musicSlice()` in `src/core/homemenu.h`, from `HomeEnvironment::musicPlayer` and `musicApp`.

| State | The slice | The hub's line |
|---|---|---|
| a player is open | the control `music` | |
| none, with a default music app | the action `music.open` | "Open Elisa" |
| no app plays audio | dimmed | "No music app installed" |

Its id, label, icon and shortcut are the same in all three. An engine that doesn't know the control type `music` gets a dimmed slice, so the menu still opens.

**Not to be merged alone:** until `main.cpp` fills in the two fields, the slice would say "No music app installed" everywhere.

**Next,** after tick-tock-controls#89, its hooking into ControlHost, and home-search's reel work: `main.cpp` and `Home.qml`.

**Interface needs,** from tick-tock-pie-engine:
1. The control type `music` in the menu format.
2. Changing one slice of the open pie in place, as `setEnabled` and `setDescription` do, but also whether it is a control or an action.
3. An action that leaves the pie open until the host says it is done: the pie has to stay when the app fails to start.
