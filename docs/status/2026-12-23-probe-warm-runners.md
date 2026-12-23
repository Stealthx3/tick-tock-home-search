# 2026-12-23 · The KRunner probe warms up before it answers (fix/probe-warm-runners)

**Status:** test fix (`tests/probe/krunner-probe.cpp`). No change to the overlay.

## What failed

Round 42's pins (Stealthx3/tick-tock-shell#146), Ubuntu 26.10 leg only (Plasma 6.7): `e2e.home-search` failed with `cmp_other=no,no`: the results for "other" are not KRunner's, in its order. The overlay showed three rows: the window "Other" and two Global Shortcuts rows from `krunner_keys` ("Keep Window Below/Above Others - Window Management"). In all four of the probe's answers (two rounds, two asks each), the probe had only the window. The Arch and Ubuntu 26.04 legs passed the same pins, and of the 26.10 runs since 12-20 only one other failed it, the same way (feat/fedora-package, 2026-12-22: the same three rows, four fresh answers with the window alone).

## Cause: a race in the test's probe, not an ordering bug

The overlay's rows are KRunner's. They are missing only from the probe, and the probe is a fresh process for every ask.

Plasma's `krunner_keys` (plasma-desktop `runners/keys/keysrunner.cpp`) works like this:
- In `init()` it starts loading kglobalaccel's shortcut list asynchronously (`GlobalAccelModel::load()`).
- `match()` filters whatever has loaded so far.
- Once the list arrives, nothing asks again.

So a fresh model's first query can come back without the runner's rows. A slow runner then produces exactly this run's result, every time. The overlay's model is long-lived and already loaded. This is the "fresh answers vary" case behind the two asks per round (docs/exit-check.md, 2026-12-11), and here it held for all four asks.

## Change

The probe asks for its first query once without printing it. Then it clears the model and asks again, printing only that answer, so its model is warm like the overlay's. The settle rules are unchanged. Each probe call takes about one settle longer, roughly 1.5 to 2 s.

## Checked

Whole shell at #146's pins with this branch, in `ticktock-dev:arch-plasma-triage` (Plasma 6.8.4): `e2e.home-search` passes. The 26.10 race could not be reproduced locally, so the proof is that leg in CI over the next rounds.
