# Exit check pre-run (release plan 7.6)

Done when (plan section 5.3): **every home slice works from every release 1 input row, and search returns the same results as KRunner.** Run 2026-12-04 on the Dell, integration build, headless nested KWin: 6/6 home-search tests pass. "e2e" is `tests/e2e/test-home-search.sh` (the labels are its result keys).

## Every home slice, every row

| Check | Result |
|---|---|
| Mouse: each of the 8 slices by click (Music dimmed: nothing happens) | pass: e2e `sl_mouse` |
| Keyboard: each slice by arrows and Enter | pass: e2e `sl_keys` |
| Touch screen: each slice by tap (KWin fake touch) | pass: e2e `sl_touch` |
| Back and out: parent node, right-click (back, then close), touch tap on parent node, Esc, touch hold | pass: e2e `bk_*`, `d_*`, `t_hold` |
| Aim and select by stroke, out to the screen edge | pass: e2e `e_*`, `h_*` |
| Summon: Meta at the pointer; the anchored fan a clock opens | pass: e2e `a_*`, `j_*` |
| Quick-selects and typing | pass: e2e `g_*`, `g2_*`, `b_*`, `x_off`. Only Meta combinations have home slices (guess; matrix open point) |
| Keyboard summon (Meta) | pass: at the pointer (maintainer, 2026-12-04) |
| Touchpad on real hardware | hand check 1 (the nested pointer reaches Qt as a touchpad) |
| Pen | hand check 2, when a tablet is attached (no fake tablet; maintainer decision 23) |
| Real mouse, touch screen, clock, power actions, fullscreen | hand checks 3 to 6 |

## Search returns the same results as KRunner

| Check | Result |
|---|---|
| `harb`, `tidewatch`, `tide`, `2+3`, `iron`, `other`: same set as KRunner's `ResultsModel`, and each group keeps KRunner's order | pass: e2e `cmp_*` |
| The intended differences: shell slices added, an open window above its app, groups arranged by rule 2.45 | pass: `core.search`, e2e `c_*` |
| Baloo file results | not provable yet: the nested session has no Baloo service; hand check 7 |

## Hand checks (Dell, Tick-Tock session)

1. Touchpad: tap Meta; aim by moving and click a slice; hold, drag to Favorites, release, then on to an app. Two-finger tap goes back, then closes.
2. Pen: Meta (or tap the clock), aim, lift on Table; the barrel button cancels.
3. Mouse: Meta, flick toward Table to the screen edge and click: the desktop shows.
4. Touch screen: tap the clock, tap a slice; press the clock, slide to a slice and lift; press and hold cancels.
5. Meta over a fullscreen video or game: the home pie opens above it.
6. Power actions for real: Lock, Sleep, then Log out (save work first).
7. Search a file name Baloo has indexed, here and in KRunner (Alt+Space): the same file results.

## Re-run 2026-12-06 (Phase 7.6), main at PR #62

The whole suite passes on the Dell in the integration build (`ctest -R home-search`: core, settings, overlay and the end-to-end test, 6 of 6), so every row above that names an e2e check still passes. Added since: Best match ranks a prefix match over a substring one and an open window above its app (unit tests, e2e); a crash loop stays down after 3 restarts in 60 s (PR #64); the overlay has roles and names for AT-SPI (PR #63). Rows marked hand check or not provable yet are unchanged. No failing row was found.
