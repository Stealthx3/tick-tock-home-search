# A long list of results no longer holds the search (2026-12-16, branch `result-rows-in-steps`)

A common first letter finds about forty results, and all of their rows were made in one step, also those far below the edge.

- **The list is made from the top, for at most 4 ms in each frame** (`SearchOverlay.qml`, `results`), until it is whole. Never in steps: a row that stays from the key before, and a row that one of the pie's slices flies to, as far down as can be seen. So nothing on the screen goes or moves for it. On a fast machine all that can be seen is there in the first step.
- The list's height, the selection and what a screen reader is told come from the controller, as before, and know the whole list from the start.
- **Measured** on the Dell (Intel GPU, 3440x1440 at 1.25, 120 Hz), medians of two runs, measured twice by turns:

| First letter | longest gap before | after | frames dropped before | after |
|---|---|---|---|---|
| d | 134 to 138 ms | 11 to 13 ms | 15 to 16 | 0 |
| s | 116 ms | 14 to 16 ms | 13 to 14 | 1 to 2 |
| c | 96 to 100 ms | 11 ms | 10 to 11 | 0 |
| b (few results) | 24 to 28 ms | 11 ms | 2 | 0 |

- **Tests:** `renderer.overlay` `aLongListComesInSteps`: 150 results; what can be seen is there at once and the rest comes in order, also when a key is typed meanwhile. `resultsKeepTheirRows` as before.

## Open points

- End pressed in the first quarter of a second jumps to a part of a very long list that is still being made.
