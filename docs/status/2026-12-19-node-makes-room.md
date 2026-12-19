# 2026-12-19: the parent's node makes room

The pie engine opens a submenu where it was clicked (its #131), and the parent's node moves beside it. `e2e.home-search` (12a1) clicked the place where the pie had been, which is now a slice of the submenu. It asks `NodePoint` for the node's place instead.

- **Pins:** the build outside `tick-tock-shell` fetches the pie engine at `a2b506a`, which has that change.
- **Nothing changes in the home pie itself:** `NodePoint` is a test hook.
