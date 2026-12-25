# The home pie's dimmed Shell slice goes (2026-12-25, branch `feat/drop-shell-slice`)

Phase 5 of the plan to fold the Tick-Tock category into Plasma's System Settings categories (the maintainer, 2026-12-23; answers of 2026-12-25). The Settings ring's dimmed **Shell** slice was meant to open the Tick-Tock category, which goes: Tick-Tock's pages now sit in Plasma's own categories (Workspace → Pies, Timepiece, Table; Appearance & Style → Pie Animations; Colors & Themes → Tick-Tock Sounds; Input & Output → Pie Input; Apps & Windows → Tick-Tock Notifications), reached through **All settings** or search.

## Done

- `settingsSlice()` (`src/core/homemenu.cpp`): no Shell slice. The ring is Network, Display, Sound, Appearance, Input and All settings.
- `core.homemenu` test: the ring's ids, and no `shell` child.

## Next

The later reskin (tick-tock-shell) may let the Settings ring open Plasma's categories.

## Open points

- A saved `[Layouts] home` that names the slice: `homeMenu()` treats an entry it cannot place as a gap that keeps its angle. Not checked by hand for an arrangement inside the Settings ring.

## Interface needs

None.
