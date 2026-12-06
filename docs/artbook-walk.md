# Artbook walk: home pie and search (2026-12-04)

Release 1 plan task 7.5. Compared against artbook 5.13 (plates `desktop-1`, `hub-home`, search overlay pp. 59 to 63) and the motion studies. Screenshots from a nested session on the Dell (Ubuntu 26.10).

## Plates

| Plate | Result | What |
|---|---|---|
| desktop-1, home pie | differs | Shape, ring, aimed wedge and dimmed state match. Slices showed text; they now name the artbook's icons (`tt-*`, tick-tock-themes#60). Power actions and the category rings have no published icon and keep system icons. The plate's slice order (a web and a messages slice, Settings at 11) is not rule 1.5's; the rule is followed. Hub's second line ("Apps · Meta") is the engine's. |
| hub-home | matches | Built (decided 2026-12-04): the pie engine's `PieController.backTarget` draws "← <target>" in the hub; home sets it in `SummonFromContext`; e2e step 12d4 checks the label and the click back (PR #66). Was:  Home in the same spot is context pies calling `SummonAt`; context pies sends the name (`SummonFromContext`); the hub's "← trip-photos.zip" needs tick-tock-pie-engine 77be6a8 or later. |
| p. 59, typing swaps the pie | differs, fixed | Search glyph, hub button glyph and one plate behind the results added; row outlines removed. |
| p. 60, grouped results | decided | maintainer, 2026-12-04 (see Decided below): no "Enter switches" hint and no footer key hints. Was:  "Enter switches" on the best row and the footer key hints are not built. |
| p. 61, sums and units | matches | Large best-match answer; Enter copies. |
| p. 62, target chip | matches | Chip after the query; target's actions first. |
| p. 63, row actions and back | matches | Buttons on Right; Backspace and Esc bring back the pie. |

Not checked by picture: pp. 61 to 63 are judged from the code and tests. The `tt-*` icons were not seen drawn (themes#60 not merged).

## Motions

| Motion (study) | Ours | Result |
|---|---|---|
| Summon (summon) | the engine's bloom | engine's |
| Typing searches: hub to field, slices give way, 120 ms | overlay fades in over 120 ms, pie hides at once | fixed: the field now morphs out of the hub over 160 ms (PR #50 to #56; the pie slices give way as it grows) |
| Best match pre-aimed, 60 ms | selected at once | fixed: the best match is pre-aimed 60 ms after the results (`aim` timer, PR #53) |
| Backspace past the first letter | restores the pie | matches |
| Home and context swap: slices fold into the hub, 90 ms | home pie closes, context pie blooms | lacks the fold (engine and context pies) |
| Reel: spin, letter tap, fold | tick-tock-controls' reel | controls' |

## Routed

- Themes: the overlay's colors; the `tt-*` glyphs.
- Pie engine: the hub's metadata line; the fold on a swap.

## Decided (maintainer, 2026-12-04)

- The home hub shows the way back to a context pie's target (built).
- The overlay gets no "Enter switches" hint and no footer key hints.

## Search, pp. 59–63

Artbook 5.13 against today's overlay (`SearchOverlay.qml`), 2026-12-04. Context pies loads this same overlay (`ContextPieSearch.qml`), so every item reaches it; "(context)" marks what only shows there. Nothing below is built yet.

### Look

1. One panel holds the field and the results; ours are two separate pieces.
2. A dotted outline of the replaced pie's ring stays above the panel; missing.
3. The best row sits under its own "BEST MATCH" heading; ours heads it with its source.
4. Headings are small spaced capitals; the shell group reads "Home pie", ours "Tick-Tock".
5. The hub button is a dotted ring; ours solid.
6. The best row says "Enter" ("Enter switches" on a window), and a footer lists the keys. The maintainer decided against both earlier on 2026-12-04.

### Behaviour

7. The web row, "Search the web for …", is always there and last (pp. 60, 61); ours only when KRunner offers it.
8. (context) The target's group is titled with the target's name; its rows read "Slice of this file's pie · 3 choices".

### Results and chips

9. Row subtitles say what a row is: "Application", "Slice · returns to the Table", "Open window · desktop 1"; ours show KRunner's text.
10. Answers: large figures ("= 94"), "Calculator · Enter copies 94"; other units follow under "ALSO" (p. 61).
11. Actions: a first button "Open", each with an icon (p. 63); ours are KRunner's actions only, text only.
12. (context) The chip is outlined in amber, after the query.

### Inputs

Nothing missing: typing, Up, Down, Tab, Right, Left, Enter, Backspace, Esc, the hub button, the context trigger, Ctrl, Alt and Meta quick-selects.

### Motion

13. The pie morphs: hub to field, slices to results (120 ms), instead of a fade.
14. The best match is aimed 60 ms after; ours at once.

### Conflicts to settle

- **Ring or list.** The motion study has the slices become results around a closing ring, best at 12 o'clock; plates 59–63 and rules 2.45, 2.46 are a list ("rows", Up and Down). No ring of results or "N more" is on these pages. Proposed: the list; the morph goes from pie to panel.
- **Size (rule 2.44, shell#58).** The plates' panel is wider than the pie. Proposed: the panel stays within the replaced pie's box (diameter, or the fan's bounding box) at its zoom, text scaled with it, results scrolling.

## Close-out (2026-12-06, Phase 7.5)

Re-checked against main: the rows above now read matches, fixed or decided, except these, which still differ and are not ours to settle in code:

- desktop-1: Power actions and the category rings have no published icon (themes); the plate's slice order question stays with the integration session.
- Home and context swap: the 90 ms fold of slices into the hub (pie engine and context pies).

No live screenshot walk was repeated for this close-out; the fixed rows rest on the unit and end-to-end tests (`morphAndPreAim`, e2e search steps).
