# 2026-12-24 · The probe's race, reproduced (fix/other-probe-order)

**Status:** test tool and notes only (`tests/probe/`). No change to the overlay or to the e2e test.

## What failed

tick-tock-shell's whole-shell CI, Ubuntu 26.10 leg (Plasma 6.7.5, KRunner 6.29, Qt 6.11.2): `e2e.home-search` failed with `cmp_other=no,no` ("the results for "other" are not KRunner's, in its order") on main run 51705611807 (12-25 ~02:00 UTC) and on shell#155's first attempt; the rerun of that job passed. Both logs show the #146 pattern: the overlay has the window "Other" and two Global Shortcuts rows from `krunner_keys` ("Keep Window Below/Above Others - Window Management"); all four probe answers have only the window, each settled at about 1.5 s.

## Cause: home-search#127's race, at a pin without #127

Both runs built home-search at `b1417f48` (shell's `version-pins.txt` since round 42). The warm-up from #127 (`bb07d65`) is not in that commit, so their probe answered from a cold model. The overlay's order was right: in the same sessions the other five queries matched KRunner, set and order, and for "other" the only difference was the two rows missing from the probe. shell#151 (round 43's pins) moves home-search to `c8cf4a0`, which has the warm-up, and its 26.10 leg passed.

How the race works, measured in a nested KWin on `ubuntu:26.10` with `dbus-monitor`:
- The probe loads the runners when it prints its runner list. `krunner_keys`'s `init()` then asks kglobalaccel for `allComponents` and every component's `allShortcutInfos`. Its first `match()` comes about 10 ms later, and filters only what has arrived.
- kglobalaccel runs inside KWin. In an idle session the last reply came about 1 ms before that match. If KWin is busy for longer (drawing the overlay on llvmpipe on a loaded runner), the match finds an empty list. Nothing asks again, so the rows never come: four cold answers in a row in one session, as in the logs.

## Reproduction

`tests/probe/probe-stall.sh <probe> <test-window> [rounds]` stops KWin for 300 ms at delays of 10 to 80 ms after the probe starts. It compares `--no-warm-up` (the old behaviour, new flag) with the default warm-up. On `ubuntu:26.10` (the CI leg's packages), 3 rounds:

- cold: 12 of 21 answers with the two rows. Every answer stalled at 10, 20 and 30 ms had only the window, the CI signature.
- warm: 21 of 21.

Without the stall, the old probe kept the rows in 30 of 30 answers: 15 on an idle machine, and 15 pinned to two CPUs with a full-screen client redrawing every frame. Four whole e2e sessions at `b1417f48`, run in parallel, also passed. That is why the race had not been reproduced locally before.

## Open points

- The upstream cause is `krunner_keys` (plasma-desktop `runners/keys/keysrunner.cpp`): it resumes matching before its list has loaded. It could `suspendMatching(true)` in `init()` until the first `modelReset`. That would be a KDE merge request; none is filed. Users meet it only on a KRunner model's first query. tick-tock-home's warm-up spends that query at start.
- tick-tock-shell's pins are not changed here. The fix reaches the shell with round 43 (shell#151).
