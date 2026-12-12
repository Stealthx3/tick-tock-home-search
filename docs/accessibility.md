# Accessibility of the search overlay (Phase 7.1)

SPDX-FileCopyrightText: Tick-Tock contributors; SPDX-License-Identifier: GPL-2.0-or-later

The overlay is a pane named "Search" while a search is active. Inside it:

| Item | Role | Name | Notes |
|---|---|---|---|
| The field | EditableText | Search | Its description is the query typed so far. |
| The result list | List | Results | |
| A section | Grouping | the section's title (Applications, Files, ...) | |
| A section heading | Heading | its text | |
| A result row | ListItem | the result's text | Description: its subtext; selectable, selected state follows the selected row. |
| The hub button | Button | Back to the pie | Its press action brings back the pie (as Backspace on an empty field). |
| The target's chip | StaticText | Searching in <target> | Only with a context pie's target (rule 2.48). |
| A result's action buttons | Button | the action's label ("Open", then KRunner's own) | Shown by Right (rule 2.46); the press action runs that action. |
| The icon tiles, the search glyph | ignored | | Decorative. |

A change in the result count is announced politely (`Accessible.announce`) half a second after the results settle: "N results", "1 result" or "No results". The field keeps the focus while Up and Down move the selection, so each move is announced: "<row>, <n> of <count>", or "<action>, action of <row>" while the action buttons show (HS-04). The fade and the fly-in say nothing. Keyboard reachability is unchanged: the panel takes the keys as before and no new focus behaviour was added.

The home pie itself, its rings and the A to Z reel are drawn by tick-tock-pie-engine and tick-tock-controls, whose roles and names are theirs. This project adds no other surface.

Proved by `accessibleRolesAndNames` (the pane, field, list, sections, rows, hub button, and the announced selection) and `accessibleChipAndActions` (the chip and the action buttons) in `tests/renderer_test.cpp`, which walk the overlay through `QAccessible`, the tree AT-SPI is built from. A screen reader's reading is a hand check (H17 in the 2026-12-06 audit: Orca announces the count and the selected row).

On the real accessibility bus (2026-12-11, the Dell, headless nested KWin with its own AT-SPI bus, walked with tick-tock-pie-engine's `tests/e2e/atspi-walk.py`), the overlay reads: panel "Search"; text "Search" (focused, described by the query); list "Results"; a panel per group; headings; list items described by their subtext, the selected one with the selected state; button "Back to the pie". Qt names the field's role "text" and the button's "button" there. A row's heading is exposed only where it shows (a group's first row), and the chip only with a target. The home pie passes the engine's own checks in the same walk.

Open (tick-tock-pie-engine): while the overlay is up, the faded pie (opacity 0, kept for its look's motions) stays on the bus as showing.
