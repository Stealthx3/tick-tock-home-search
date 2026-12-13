# Context falls back to the Table's pie (2026-12-13, branch `context-table-fallback`)

The Context slice asks tick-tock-context-pies for the context pie of what is under the home pie (ShowContextAt). Over the empty Table that answered false, and nothing opened. tick-tock-table#124 adds `org.kde.plasmashell /org/ticktock/Table org.ticktock.Table.ShowTablePieAt(int x, int y) -> bool` (global logical coordinates): the pie a right-click there gives, so the Table pie on bare wallpaper and a widget's pie on a widget. It is false when no Table is there, a window covers the point, or the overlay is up.

- **main.cpp:** when ShowContextAt answers false (or fails), Context calls ShowTablePieAt at the same point, the home pie's summon point. If that is false too, nothing opens, as before, and the log says so: "Context: no Table pie at x,y either; nothing opens". A Table pie is logged as "Context: the Table's pie at x,y". Both calls are asynchronous, so the home pie's Swap close is unchanged.
- **e2e:** the stand-in (`ticktock-home-fake-windows`) has no context pie at x = 300 and 301. With `--table` it stands in for table's method, which has no Table at x = 301; it runs only around these steps. Context at 300,400 asks the Table (`ShowTablePieAt 300 400`) and logs its pie. At 301,400 it asks, gets false, and logs nothing opening (`k_table`, `k_table_log`).
- **Dell** (dell-slot; integration build with this branch, controls at main 1558837): 8/8 home-search tests, one e2e run (504 s). `k_table=2,ShowTablePieAt 300 400|ShowTablePieAt 301 400|`, `k_table_log=1,1`; every other key as before, including the shortcut keys (s_), although the stand-in briefly owns org.kde.plasmashell. No coredumps.

## Open points

- A hand check once table#124 is in the session: Context over bare wallpaper opens the Table pie, over a widget its pie.
