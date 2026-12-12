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

## Re-run 2026-12-11 (Phase 7, second pass after the audit), main at PR #98

Dell, integration build from every main (shell, pie-engine, input, themes, controls at their mains of 2026-12-11), headless nested KWin, `ctest -R home-search --no-tests=error`, one e2e test run each time.

- **Main as it was:** 5 of 6. Core, settings and overlay passed; the e2e failed one row, "other" (`cmp_other=no,no`). Every other row that names an e2e check passed, the crashes and the loop guard included.
- **Why:** after the Dell's rebuild, Discover's AppStream runner answers "other" ("Get Memorize…" and two more), but not every time. One fresh KRunner model answered with those rows and the global shortcuts' two, the next with neither (8 rows, then 3). One fresh answer is not a stable measure for those runners. The comparison now asks KRunner twice per round: rows in both answers must be in the overlay, every overlay row must be in one of them, and the order is checked against an answer that holds all the overlay's rows. Missing stable rows, invented rows and a swap within a category still fail (checked offline on that run's files).
- **This PR:** 6 of 6, every comparison `yes,yes`.

| Row | Result |
|---|---|
| Every home slice from mouse, keys and touch (`sl_*`), back and out, strokes, summons, quick-selects and typing | pass: e2e, unchanged |
| Search returns the same results as KRunner (`cmp_*`) | pass: e2e, with the two-answer comparison above |
| The intended differences (shell slices, a window above its app, groups) | pass: `core.search`, e2e |
| Crash recovery (7.2): back within 5 s, one real action after, the loop guard | pass: e2e. New: each restart is timed, crash to the new process owning `org.ticktock.Home` (`u_back=2.1,1.9,2.1` s, must be at most 5), and the restarted app opens the home pie on Meta at the pointer and closes it on Esc (`u_after`). Loop guard `u_loop=up,up,down,3`; the 4 crashes left no core (`v_crashes=4,4,4`, no coredumpctl entry in the run's window). |
| Accessibility (7.1) | pass: `accessibleRolesAndNames`, and new `accessibleChipAndActions` (the chip, the "Open" and action buttons). A real AT-SPI walk on the Dell (the pie engine's `atspi-walk.py`, own accessibility bus): the home pie passes every engine check (Pane "Pie menu", levels as popup menus, named slices, aim announced and selected). The overlay is a panel "Search" with the field (text "Search", described by the query), the list "Results", groups, headings, rows (list item, described by their subtext, selected follows the selection) and the button "Back to the pie". Hidden headings and the chip without a target are no longer exposed. |
| Baloo file results | not provable yet: no Baloo in the nested session; hand check 7 |
| Touchpad, pen, real mouse, touch screen, fullscreen, power actions | hand checks 1 to 6, unchanged |

Open, not ours: while the overlay is up the pie's tree stays on the accessibility bus as showing (the PieView is faded to opacity 0, not hidden, so its look can still run its motions). A screen reader follows the focus, which is in the field, but a flat review sees both. That is tick-tock-pie-engine's to expose (a look at opacity 0 as not showing, or a property the host sets).

### Hand checks added

8. Orca: open the overlay, type, Up and Down: Orca reads the result count and each selected row with its place ("Harbormaster, 2 of 5"); Right reads the action ("Open, action of …").
9. Type `other` in KRunner (Alt+Space) and in the overlay: the same rows, Discover's "Get …" rows included if KRunner shows them.
