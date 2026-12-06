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
| The icon tiles | ignored | | Decorative. |

A change in the result count is announced politely (`Accessible.announce`) half a second after the results settle: "N results", "1 result" or "No results". The fade and the fly-in say nothing. Keyboard reachability is unchanged: the panel takes the keys as before and no new focus behaviour was added.

Proved by `accessibleRolesAndNames` in `tests/renderer_test.cpp`, which walks the overlay through `QAccessible`.
