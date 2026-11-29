# Status

## Check first: KRunner's grouping and ranking, and a context pie's target (answered 2026-11-29)

Measured with `tests/probe/` (`ticktock-krunner-probe` runs queries through KRunner's own `KRunner::ResultsModel`; `probe-session.sh` runs it in a headless nested `kwin_wayland --virtual` with a test app "Tidewatch" whose window "Tide tables" is open). KRunner 6.32 with KWin 6.8.3 (Arch); KRunner 6.24 with KWin 6.6.7 (Ubuntu 26.04) behaves the same in the end-to-end test.

**Grouping by source: yes.** `ResultsModel` is a flat list, already sorted: rows of one category stay together, categories in order of their category relevance, rows by relevance inside. Each row has `CategoryRole` (the runner's category: "Windows", "Applications", "System Settings", "Calculator", "Global Shortcuts", ...), `CategoryRelevanceRole`, `RelevanceRole`, `SubtextRole`, `ActionsRole`, `UrlsRole`, and `getQueryMatch()` gives the runner's id (`windows`, `krunner_services`, `krunner_systemsettings`, `calculator`, `krunner_keys`, `baloosearch`, `krunner_webshortcuts`, ...). Mapping runner ids to the overlay's sources (rule 2.45) is a table in the core. `run(index)` and `runAction(index, n)` run a result as KRunner would.

**Best match: yes, mostly.** The first row is KRunner's best match ("2+3" gives the calculator's answer "5" alone; "tide" gives the window first).

**An open window above its app: not always.** "tide" (matches the window's title): Windows 100 above Applications 50, as rule 2.45 wants. "tidewatch" (the app's own name): the app is first (category relevance 100) and its window second (30), so Enter would start a second copy. The overlay therefore applies the rule itself, in `src/core/search.h`: a window ranks above the app that owns it. KRunner's window results carry no app id (id `windows_0_{uuid}`, no data or URLs); KWin's D-Bus `getWindowInfo(uuid)` names the window's `desktopFile` ("org.ticktock.Tidewatch"), and app results carry `applications:<desktop id>` as data, so the two can be paired. The host makes that one D-Bus call (it talks to KWin), the renderer and core do the rest.

**A context pie's target as a filter: not through KRunner.** A KRunner query is only a string (`RunnerContext` has no target, URL or MIME type). What KRunner offers is choosing *which runners* answer: single runner mode (`ResultsModel::singleRunner`, checked: "tide" with `krunner_services` alone returns only apps) and `RunnerManager::setAllowedRunners()`. So the target goes to the overlay, not to KRunner: the context pie hands over its own menu (menu model v1) and the target's name for the chip. The overlay searches that menu itself, every level, and lists it first (rule 2.48), then KRunner's results (to come with context pies: "Open with" for a file from its MIME type through KService, and KRunner limited to apps and settings while the chip is there). Backspace past the first letter removes the chip and the search covers every runner again. Built and tested in the core and renderer (`SearchController.start(text, targetLabel, targetMenu)`); no context pie exists yet to send one (tick-tock-context-pies).

## Milestone M3 (home pie and search): built, in review

Branch `m3-home-search`. **Exit check, my share of M3** — *typing in the home pie swaps it for the overlay with grouped KRunner results and Enter launches the best match, in the nested kwin_wayland session, with an end-to-end test; every home slice that exists works from the mouse, keyboard and touchpad rows*: **passed** in the lab, three runs in a row each on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), as `tick-tock-home-search.e2e.home-search` in tick-tock-shell's integration build. The test, in a headless nested KWin with no KWin plugin:

1. Meta (through the home's KWin script) opens the home pie at exactly the pointer (500, 400), with the eight slices in order, Windows, Context and Music dimmed.
2. Typing "harb" swaps the pie for the overlay; its results are the same set as KRunner's own `ResultsModel` for "harb" (compared with the probe), grouped; the best match is Harbormaster; Enter launches it (its window starts) and closes the pie.
3. "tidewatch" names an app whose window is open: the overlay's first group is Open windows with "Tide tables" (KRunner itself ranks the app first); Enter switches to that window, and no second copy starts.
4. Arrow keys aim; typing opens the field; Backspace on the first letter keeps the empty field; Backspace on the empty field and Esc bring back the pie with the same aim (rule 2.49); Esc in the pie closes it.
5. Mouse: a loose flick toward Table, far past the drawn pie, and a click choose Table.
6. Keyboard: Right steps to Power actions (skipping the dimmed slices), Enter opens its ring, Right aims Lock, Enter chooses it (power actions run dry in the test).
7. Quick-select: Meta+T chooses Table at once (plate p. 58).
8. Touchpad (KWin's fake pointer reaches Qt as a touchpad): one stroke through Favorites to its first app launches it.

What this project adds:

- **The home pie as a menu** (`src/core/homemenu.h`): Apps, Windows, Context, Table, Power actions, Settings, Music, Favorites, clockwise from the top (rule 1.5; Context at 3 o'clock, Power actions at 6 o'clock). Apps: Recent, All apps, Files, Internet, Office, Media, Games, Tools (decision log). Power actions: Lock, Log out, Sleep, Hibernate, Restart, Shut down, each dimmed in place when the session does not allow it. Settings: Network, Bluetooth, Display, Sound, Appearance, Input, Shell, All settings. Favorites: a ring of pinned apps; a pinned app that is gone stays dimmed in its slot. Windows, Context and Music are dimmed in place, their descriptions saying which component brings them. Tests: the order and directions, the rings, the format round trip, and **every enabled leaf chosen by a mouse or touchpad stroke, by clicks after Meta, and by the arrow keys and Enter; dimmed ones never run**; quick-selects.
- **The search overlay** on the KRunner framework: the core's model (`src/core/search.h`: sources, the window-above-app rule, best match, answers, a target's actions first, the web last; the field's keys: typing, Backspace, Esc, Enter, Up, Down, Tab, Shift+Tab, Right, Left, a click), `SearchController` on KRunner's own `ResultsModel` with KRunner's own configuration, and the placeholder `SearchOverlay.qml` (field where the hub was, chip, groups, best match in the accent, actions row, hub button). The shell's own slices are found too (Table with Meta+T, plate p. 58). Combinations with Ctrl, Alt or Meta still go to the pie (rule 2.44). Arithmetic answers copy on Enter (rule 2.47).
- **`tick-tock-home`** (host): Meta through its own KWin script (`kwinscript/`, the first test's pattern) with the pointer position; a full-screen layer-shell overlay with exclusive keyboard; the home menu built from KService, the favorites and Plasma's session management at each summon; apps through KIO, power actions through `SessionManagement` (Plasma's confirmations apply), the Table through KWin's `showDesktop`, settings pages through `systemsettings`. D-Bus `org.ticktock.Home` `/Home` (`SummonAt`, and test properties). `TICKTOCK_HOME_DRY_RUN=1` logs power actions instead of running them. It takes over from tick-tock-input's first-test window list for Meta; enable one of the two KWin scripts.
- **Tests**: core (home menu from every row, search model), renderer (offscreen, with no KRunner runner, as the Plasma-free CI job has none), the end-to-end exit check above, and the probe.

Found on the way, outside this project:

- **tick-tock-input: a still pointer took the keyboard's aim** (pull request [Stealthx3/tick-tock-input#4](https://github.com/Stealthx3/tick-tock-input/pull/4)). Qt Quick re-sends hover events at an unmoved pointer whenever the scene changes; the input layer took each for motion, switched to a node chain and aimed the hub, so after every arrow key the aim was lost while the pointer rested on the pie (always, after Meta). `Home.qml` carries a marked WORKAROUND until the pull request merges and the pin moves; with the fix, the e2e test passes without it.
- **KWin 6.8.3 crashes in a headless session** (`EffectsHandler::startupAdded`, from `XdgActivationV1Integration::requestToken`) when a window of an app with startup notification asks for an activation token. The test apps' desktop files set `StartupNotify=false`. To report upstream (KDE bug tracker) after a check against KWin master.
- **KWin 6.6.7 takes the keyboard from an exclusive layer-shell surface when the activity manager starts** (a new current activity activates a window). In the nested test the first search started `kactivitymanagerd`; the test now starts it first, as a login session does. To check in a real 6.6 session, then report upstream if it also happens on an activity switch.
- In a fresh session KService lists apps only through the XDG menu, so the test sets `XDG_MENU_PREFIX=plasma-` as startplasma does. KIO's launch jobs hold an event loop locker that quit the host when released with its window hidden; the host turns the quit lock off. KIO's dialogs (a web search with no browser) need a `QApplication`; the host uses one.

## Needs real hardware or a real session

- **Meta in a full login session** with plasmashell (tick-tock-shell's checklist): which program owns Meta (Open points, 1).
- **Power actions for real**: lock, log out, sleep, hibernate, restart and shut down run dry in the tests; `SessionManagement`'s capabilities and confirmations need logind and a real session.
- **Touchpad as itself**: the nested session's pointer reaches Qt as a touchpad, so the "touchpad" stroke and the "mouse" flick test the same path; a real mouse and touchpad (and per-device tuning) need hardware (tick-tock-input, open point 6).
- **Touch screen and pen rows** on the home pie: the engine and input layer cover them; the home pie's slices have no row-specific code, but they are untested on devices.
- KWin 6.6's focus behaviour above, in a real 6.6 session.

## Next

- Review and merge this branch; tick-tock-shell moves the pin. Merge tick-tock-input#4, then drop the WORKAROUND in `Home.qml`.
- With context pies: send a context pie's target into the overlay (`SearchController.start(text, targetLabel, targetMenu)`), "Open with" from KService, KRunner limited to apps and settings while the chip is there; the Context slice swapping in the context pie.
- With the window overview (tick-tock-windows): the Windows slice. With the controls (tick-tock-controls): the A to Z reel for All apps and long Apps groups. With themes: the look, and editing Favorites.

## Open points

Design questions the documents do not answer; each has a marked placeholder in code (`PLACEHOLDER`, `GUESS` or "interpretation").

1. **Who owns Meta in a full Tick-Tock session.** Proposal for tick-tock-shell: the Tick-Tock shell package carries no launcher widget, so plasmashell registers no Meta; the `tick-tock-home` KWin script owns it, and the first test's script is not installed in the session. To check in a real login session. Whether Alt+Space keeps opening plain KRunner, and tap versus hold versus double-tap on Meta, stay open (case study p. 38); nothing here registers Alt+Space.
2. **Quick-selects of the home slices**: only Meta+T for Table is drawn (plate p. 58). Meta+A, W, C, P, S, M and F are guesses (matrix open point: "Meta for shell slices"); the ring items have none. In a real session KWin's and Plasma's own Meta shortcuts (Meta+W for Overview, Meta+L, Meta+P, ...) reach KWin first, so those combinations need settling with the matrix (plan section 9: shortcuts against KWin's).
3. **Power actions ring**: six slots, with Hibernate after Sleep as the default icon set draws it (rule 1.5 lists five; the case study says "the sleep modes"); order is the icon set's (no plate draws the ring). Log out, Restart and Shut down ask first when the person's Plasma settings say so; Lock, Sleep and Hibernate run at once.
4. **Settings ring**: each slice opens its System Settings page until the controls thread decides which become controls inside the pie; which page "Input" opens (the mouse page) is a guess; Shell is dimmed until tick-tock-themes has Tick-Tock's settings.
5. **Apps ring**: how freedesktop.org categories fall into Internet, Office, Media, Games and Tools is a guess; Recent is dimmed until the activity history is read (plasma-activities-stats, host code); All apps and groups of more than eight show as the engine's list until the reel; Files opens the default file manager (interpretation).
6. **Favorites**: read from `tick-tock-homerc` `[Favorites] Apps=` (placeholder storage until the settings framework is chosen, plan section 10); a new person's favorites are a placeholder list of installed KDE apps.
7. **Table**: shows Plasma's desktop through KWin until tick-tock-table exists (interpretation).
8. **Overlay order**: the best match's group first, then rule 2.45's order, other runners just before the web, and the web never the best match unless it is alone (interpretation of the plates and "the web last"). The shell's slices that are found are leaves only, without the apps KRunner already finds, with their place ("Power actions") as subtext. Group headings' wording is a placeholder.
9. **Overlay keys**: Shift+Tab goes to the previous group; Right again steps along a result's actions, Left back and then hides them; with a chip, Backspace on the empty field removes the chip, and the next one brings back the pie (interpretation of rules 2.46, 2.48 and 2.49). "A second Esc closes it" is the pie's own Esc: back a level in a submenu, close at the top.
10. **Motion studies against the artbook**: the motion studies' "Typing searches" (a guess) turns the slices into results around the ring with the best match pre-aimed at 12 o'clock; artbook edition 5.11 (plates pp. 58 to 62) draws a grouped list under the field. This follows the artbook; the motion studies' owner may want to redraw the study. The swap's 120 ms is the study's guess.
11. **Overlay sizes** (field 320 by 40, rows 34, list width 380) are placeholders until tick-tock-themes.

Inherited from M0: placeholder names chosen by the integration session (CMake package `TickTockHomeSearch`, target `TickTock::HomeSearchCore`, QML URI `org.ticktock.homesearch`; now also the app `tick-tock-home`, D-Bus `org.ticktock.Home`, KWin script `tick-tock-home`), to confirm before others depend on them; toolchain minimums follow the 6.6 LTS question (plan section 10).

## Interface needs

- **tick-tock-input** ([#4](https://github.com/Stealthx3/tick-tock-input/pull/4)): drop pointer reports that are not motion. Also, for every pie (rule 2.44: typing in *any* pie opens the search): the home host catches typed letters with `Keys.onPressed` on `PieInputArea` before the input layer sees them; context pies will need the same, so a typed-text signal from `PieInputArea` would serve both (not urgent).
- **tick-tock-shell, development images and CI (`ci/install-deps.sh`)**: Arch plasma-free profile: `krunner` (it pulls no Plasma package); Ubuntu: `libkf6runner-dev libkf6service-dev libkf6kio-dev`. Until then the lab runs those containers as root and installs them first (CLAUDE.md).
- **tick-tock-shell, the session**: start `tick-tock-home` and enable the `tick-tock-home` KWin script (not the first test's); it registers `org.ticktock.Home`. Then move this project's pin.
- **tick-tock-context-pies**: to send a target, call `SearchController.start(text, targetLabel, targetMenu)` with the context pie's menu document (menu model v1); results that are the target's own slices come back as `sliceRequested(path, actionType, actionArgs)`.
- **tick-tock-pie-engine**: none. The overlay reads the newest level's hub from `PieController.levels` and uses `summonJson`, `dismiss`, `quickSelect` and `open` by name.
