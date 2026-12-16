# tick-tock-home-search

Home pie and search for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 3.

Part of the Tick-Tock release 1 candidate: install the [.deb from tick-tock-shell](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212).

The eight home slices (Apps, Windows, Context, Table, Power actions, Settings, Music, Favorites) with the Power actions and Favorites rings, the search overlay on KRunner, and Ctrl, Alt and Meta quick-selects. The Music slice stays dimmed in its slot until the music pie arrives after release 1.

| | |
|---|---|
| Depends on | tick-tock-pie-engine, tick-tock-input; the reel from tick-tock-controls. |
| Builds on | The KRunner framework (`RunnerManager`, `ResultsModel`) and its runners, Baloo, KDE session and power services. |
| First prototype | Typing in the home pie swaps it for the search overlay with grouped KRunner results; Enter launches the best match. |
| Done when | Every home slice works from every release 1 input row, and search returns the same results as KRunner. |
| Check first | Whether KRunner's results model gives the grouping and ranking needed, and how a context pie's target is passed in as a filter. |
| Design sources | Artbook rule 1.5 and rules 2.44 to 2.49 (pp. 58 to 62); case study pp. 37 and 38. |

## Release 1 candidate, as it runs today

Screenshots of the home pie and search from the release 1 candidate (this repository at the commit the candidate pins), in a nested KWin at 1366 × 768 with the Ember theme and Plasma's default wallpaper.

<table>
<tr>
<td colspan="2"><img src="docs/readme/shot-home-pie.jpg" alt="The home pie open in the middle of the screen with the Apps slice aimed: Apps, Windows, Context, Table, Power actions, Settings, Music (dimmed) and Favorites around a hub that names the aimed slice."></td>
</tr>
<tr>
<td colspan="2"><sub><b>The home pie.</b> Meta opens it at the pointer; the hub names the aimed slice. Music opens the music control while a player is open, else it starts the default music app (the picture is from before that: it was dimmed).</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/readme/shot-apps.jpg" alt="The Apps ring opened where Apps was chosen, with Recent, All apps, Files, Internet, Office, Media, Games and Tools, and the Home crumb below it."></td>
<td width="50%"><img src="docs/readme/shot-search.jpg" alt="The search overlay for the query term: Konsole as the best match, then more applications."></td>
</tr>
<tr>
<td><sub><b>Apps.</b> Grouped as KDE's application menu groups them; a group with no apps is dimmed.</sub></td>
<td><sub><b>Search.</b> Typing in the home pie swaps it for KRunner's results; Enter launches the best match.</sub></td>
</tr>
</table>

## Roadmap

Tick-Tock grows one form factor at a time, on the same pie engine. Every release keeps the earlier ones working.

| Release | What it adds | First hardware |
|---|---|---|
| **Release 1** (release candidate now) | The desktop and laptop shell on KDE Plasma 6 (Wayland): the home pie and search, controls inside the pie, context pies, the Timepiece, notifications, the window overview, the Table and widgets, and themes. Mouse, touchpad, keyboard, pen and touch screen. Shipped as a `.deb` for Ubuntu 26.04. | A Linux desktop and a 2016 laptop as the low-end floor |
| **Release 1.5** | Gestures and game controllers on the desktop: shared hold timings, a gesture vocabulary in the input layer, and SDL3 controllers working alongside KWin. | The same machines, plus a desktop controller |
| **Release 2** | PC handhelds: a 10-foot-friendly layout driven by the controls and the touch screen. | Steam Deck |
| **Release 3** | The living room: TV and remote, with a game mode. | A home theater PC |
| **Release 4** | Tablets. | A Linux tablet |
| **Later** | Phones, watches and XR, on thin hosts around the same portable core. | |

Alongside the releases, **Tick-Tock OS** is planned: an Ubuntu 26.04 LTS based distribution with Tick-Tock as its default session, starting after the first package release.

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
