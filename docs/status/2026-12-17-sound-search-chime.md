# 2026-12-17: choosing a search result chimes (round 32)

The maintainer, 2026-12-17 (sounds thread's listening page): choosing a search result plays the select chime, as choosing a slice does. Before, the whole search was silent.

## Done
- `SearchController::chosen()`: a result was chosen and runs (a KRunner result, a slice found in the home pie, Open with, a web search) or an answer was copied. Not for a ring of the home pie (the pie comes back there with its own sound), nor when nothing runs (a web row with no address).
- The home app plays the pie look's `select` on it, in the Pies category.

## Tests
`renderer`: `typingFindsTheShellsSlices` (one chime for Enter on the Table slice), `webRowWithNoAddressKeepsTheOverlay` (none).
