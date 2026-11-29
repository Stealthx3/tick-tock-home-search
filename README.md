# tick-tock-home-search

Home pie and search for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 3.

The eight home slices (Apps, Windows, Context, Table, Power actions, Settings, Music, Favorites) with the Power actions and Favorites rings, the search overlay on KRunner, and Ctrl, Alt and Meta quick-selects. The Music slice stays dimmed in its slot until the music pie arrives after release 1.

| | |
|---|---|
| Depends on | tick-tock-pie-engine, tick-tock-input; the reel from tick-tock-controls. |
| Builds on | The KRunner framework (`RunnerManager`, `ResultsModel`) and its runners, Baloo, KDE session and power services. |
| First prototype | Typing in the home pie swaps it for the search overlay with grouped KRunner results; Enter launches the best match. |
| Done when | Every home slice works from every release 1 input row, and search returns the same results as KRunner. |
| Check first | Whether KRunner's results model gives the grouping and ranking needed, and how a context pie's target is passed in as a filter. |
| Design sources | Artbook rule 1.5 and rules 2.44 to 2.49 (pp. 58 to 62); case study pp. 37 and 38. |

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
