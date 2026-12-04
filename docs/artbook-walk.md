# Artbook walk: home pie and search (2026-12-04)

Release 1 plan task 7.5. Compared against artbook 5.13 (plates `desktop-1`, `hub-home`, search overlay pp. 59 to 63) and the motion studies. Screenshots from a nested session on the Dell (Ubuntu 26.10).

## Plates

| Plate | Result | What |
|---|---|---|
| desktop-1, home pie | differs | Shape, ring, aimed wedge and dimmed state match. Slices showed text; they now name the artbook's icons (`tt-*`, tick-tock-themes#60). Power actions and the category rings have no published icon and keep system icons. The plate's slice order (a web and a messages slice, Settings at 11) is not rule 1.5's; the rule is followed. Hub's second line ("Apps · Meta") is the engine's. |
| hub-home | differs | Home in the same spot is context pies calling `SummonAt`; context pies sends the name (`SummonFromContext`); the hub's "← trip-photos.zip" needs tick-tock-pie-engine 77be6a8 or later. |
| p. 59, typing swaps the pie | differs, fixed | Search glyph, hub button glyph and one plate behind the results added; row outlines removed. |
| p. 60, grouped results | differs | "Enter switches" on the best row and the footer key hints are not built. |
| p. 61, sums and units | matches | Large best-match answer; Enter copies. |
| p. 62, target chip | matches | Chip after the query; target's actions first. |
| p. 63, row actions and back | matches | Buttons on Right; Backspace and Esc bring back the pie. |

Not checked by picture: pp. 61 to 63 are judged from the code and tests. The `tt-*` icons were not seen drawn (themes#60 not merged).

## Motions

| Motion (study) | Ours | Result |
|---|---|---|
| Summon (summon) | the engine's bloom | engine's |
| Typing searches: hub to field, slices give way, 120 ms | overlay fades in over 120 ms, pie hides at once | differs: no hub-to-field morph (a guess in the study) |
| Best match pre-aimed, 60 ms | selected at once | differs by 60 ms |
| Backspace past the first letter | restores the pie | matches |
| Home and context swap: slices fold into the hub, 90 ms | home pie closes, context pie blooms | lacks the fold (engine and context pies) |
| Reel: spin, letter tap, fold | tick-tock-controls' reel | controls' |

## Routed

- Themes: the overlay's colors; the `tt-*` glyphs.
- Pie engine: the hub's metadata line; the fold on a swap.

## Decided (maintainer, 2026-12-04)

- The home hub shows the way back to a context pie's target (built).
- The overlay gets no "Enter switches" hint and no footer key hints.
