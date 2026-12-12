# Phase 7, second pass after the audit (2026-12-12, branch `phase7-rerun`)

On main at #98, on the Dell's integration build from every main of 2026-12-11 (headless nested KWin, `--no-tests=error`, one e2e run each).

- **7.6, exit check** (`docs/exit-check.md`, "Re-run 2026-12-11"): main failed one row, "other" (`cmp_other=no,no`). After the Dell's rebuild, Discover's AppStream runner sometimes answers "other" and sometimes not, and the global shortcuts' rows the same: two fresh KRunner answers gave 8 rows and 3. The comparison now asks KRunner twice per round: rows in both must be in the overlay, every overlay row in one of them, order checked against an answer holding all the overlay's rows. With it: 6 of 6.
- **7.2, crash recovery:** the e2e now times each restart (crash to the new process owning `org.ticktock.Home`; at most 5 s; 2.1, 1.9 and 2.1 s on the Dell) and does one real action on the restarted app (Meta opens the home pie at the pointer, Esc closes it). Loop guard and no-core as before.
- **7.1, accessibility:** new `accessibleChipAndActions` (the chip, "Open" and the action buttons; the test runner got a match with an action). A real AT-SPI walk on the Dell: the home pie passes the engine's checks, the overlay's tree has every role and name (`docs/accessibility.md`). Hidden headings and a chip without a target are no longer exposed. Nothing else in this project's surfaces changed since 12-06 without a role and name.
- **7.5, artbook:** `docs/artbook-walk.md`, "Close-out, second pass": every row the audit touched now matches, is fixed (PR) or decided; still differs only desktop-1's missing icons (themes) and the plate's slice order (integration).

## Open points

- tick-tock-pie-engine: the faded pie stays on the accessibility bus as showing while the overlay is up.
- Hand checks for the maintainer's sheet: `docs/exit-check.md`, hand checks 1 to 9 (8: Orca in the overlay; 9: "other" in KRunner and the overlay).
