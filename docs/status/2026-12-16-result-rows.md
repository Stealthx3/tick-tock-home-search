# A result that stays keeps its row and its icon (2026-12-16, branch `result-rows`)

Found by the animations thread while recording frames: while typing, every result's icon goes blank on each key and comes back 60 to 100 ms later.

- **Cause.** The overlay's rows had the controller's lists as their models, and each key replaces those lists, so every row was made anew. A row's icon is built a few frames after its text (24 ms, and 16 ms more for each row above it), which is right for a new row and was the blank for the others.
- **Fix.** Each result has a name that stays from key to key (`key`: its source with KRunner's match id, or the slice's path; the web row is one row whatever is typed). `SearchOverlay.qml` brings its rows to the new list by those names (`keep()`): what stays is kept, moved to its place and told only what changed; what is gone goes; what is new gets a row, and its icon a moment later, as before. The groups are kept the same way.
- Where a slice flies to is taken again after each such change, since rows now move.
- **Tests:** `renderer.overlay` `resultsKeepTheirRows`: from one letter to two, each result that stays has the same row and the same icon item at once, every result has a row and a name of its own, the rows are in the list's order on screen, and Backspace brings the others back.
- Ubuntu 26.04 image: 8/8 tests without a session; `e2e.warmup`, `e2e.outputs` and `e2e.home-search`. The Dell: the same three e2e (home-search 509 s, every comparison with KRunner `yes,yes`), no coredumps.

## Open points

- Not looked at frame by frame again: the animations thread's recording is the check that nothing blinks any more.
- tick-tock-context-pies shows the same overlay and gains the same.
