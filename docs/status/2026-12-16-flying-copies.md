# The search keeps its copies of the pie's slices (2026-12-16, branch `flying-copies`)

The maintainer on round 30: "There is a noticeable lag when opening the A-Z reel from a pie."

## What was slow here

`SearchOverlay.qml` has a copy of each of the pie's slices, icon and label, for the morph to the search: the pie hides its own and the copies fly to their rows. It made all of them anew with every change of the pie: each summon, each step of the aim, each level opened, searched or not. For All apps that was 233 icons and labels nobody saw: in Qt's profiler 395 of the 447 ms between the choice and the reel's being there (the real tick-tock-home of round 30, an optimised build, 233 launchers, 3440 x 1440 at 1.25, the Dell's GPU, its clock held up). #109 has since made each copy cheaper (its `ThemeIcon` in place of an `IconImage`), but not fewer.

The hidden search field did the same with its magnifier: an `IconImage` looks its icon up in the icon theme again with every change of its size, and the field takes a new size with each pie that opens.

## What changed

- **The copies are kept** from one pie to the next and only told what to show, so an icon that stays costs nothing. New ones are made one at a time once the pie is at rest (250 ms), not in a summon, a step of the aim or the opening of a level.
- **The first letter finds them there.** If it comes sooner, the missing ones are made then, before the morph's first frame, so the morph looks as before. The warm-up at login makes the home ring's (`prepare()`).
- **None for a list, a reel or a control**, whose slices the pie does not draw; Home.qml does not read such a level for the overlay at all unless there is a search (each read converts every slice).
- The search field's magnifier is a `ThemeIcon`.
- tick-tock-context-pies shows the same overlay and gains the same.
- **Log:** home times each control and search it opens, from the release or the key: "that reel of 233: there N ms after the choice, first frame drawn at N ms, last at N ms (N frames, longest wait N ms)".

A first version made the copies only when a search started: summons became quicker, and the first letter 65 ms slower (Ubuntu 26.04 image: 4 to 69 ms). Hence the kept copies.

## Measured

On the Dell (as above), 4 starts each, every build checked for the version it holds; "the look's fix" is ThemedLook without slice items for a reel's level, patched in on the Dell only:

| medians | main (with #109) | with this change |
|---|---|---|
| the reel's first frame, later by pointer, with the look's fix too | 110 ms | 46 ms |
| the same, first after login | 279 ms | 86 ms |
| the same, later by keyboard | 170 ms | 101 ms |
| later by pointer, this change alone | 544 ms | 531 ms |
| first after login, this change alone | 908 ms | 790 ms |
| each step of the aim (pointer's handling) | 8.2 ms | 5.4 ms |
| a summon's first frame, two pairs of runs | 88 and 70 ms | 65 and 69 ms |
| the first letter's first frame, two pairs | 59 and 65 ms | 64 and 70 ms |

- So this change pays with the look's fix, where it is the larger part of what is left, and with each step of the aim. The gain on a summon differs between the two pairs of runs. The first letter is not slower beyond its spread: 97 to 173 ms for a login's first search (KRunner starting), 5 to 21 ms for later ones, before and after.
- Round 30, before #109: 904 ms and, first after login, 1181 ms.

## Tests

- `renderer.overlay` `flyingCopiesAreKept`: a ring that opens makes none at once and has all soon after; the aim moves, the same copies; another ring and a letter at once: its slices, on the same copies, before the morph's first frame, seen both ways; none for a list, a reel or a control.
- Ubuntu 26.04 image: 8/8 tests without a session, three times; `e2e.warmup`, `e2e.outputs` and `e2e.home-search`.
- The Dell: the same three e2e (home-search 517 s, `a_first_frame=80,68,ok`, every comparison with KRunner `yes,yes`), no coredumps.

## Open points

- The other half of the reel's lag is tick-tock-themes' (ThemedLook makes a hidden slice item for each app of a reel's level); routed through tick-tock-shell. With both, 46 ms (above).
- Harness and raw logs: on the Dell in `~/tt-work/home-search/reel/`.
