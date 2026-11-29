# Status

## Check first: KRunner's grouping and ranking, and a context pie's target (answered 2026-11-29)

Measured with `tests/probe/` (`ticktock-krunner-probe` runs queries through KRunner's own `KRunner::ResultsModel`; `probe-session.sh` runs it in a headless nested `kwin_wayland --virtual` with a test app "Tidewatch" whose window "Tide tables" is open). KRunner 6.32 and KWin 6.8.3 (Arch); the Ubuntu 26.04 image (Plasma 6.6.7) has the runners but no KRunner headers, see Interface needs.

**Grouping by source: yes.** `ResultsModel` is a flat list, already sorted: rows of one category stay together, categories in order of their category relevance, rows by relevance inside. Each row has `CategoryRole` (the runner's category: "Windows", "Applications", "System Settings", "Calculator", "Global Shortcuts", ...), `CategoryRelevanceRole`, `RelevanceRole`, `SubtextRole`, `ActionsRole`, `UrlsRole`, and `getQueryMatch()` gives the runner's id (`windows`, `krunner_services`, `krunner_systemsettings`, `calculator`, `krunner_keys`, `baloosearch`, `krunner_webshortcuts`, ...). Mapping runner ids to the overlay's sources (rule 2.45) is a table in the core. `run(index)` and `runAction(index, n)` run a result as KRunner would.

**Best match: yes, mostly.** The first row is KRunner's best match ("2+3" gives the calculator's answer "5" alone; "tide" gives the window first).

**An open window above its app: not always.** "tide" (matches the window's title): Windows 100 above Applications 50, as rule 2.45 wants. "tidewatch" (the app's own name): the app is first (category relevance 100) and its window second (30), so Enter would start a second copy. The overlay therefore applies the rule itself, in `src/core/search.h`: a window ranks above the app that owns it. KRunner's window results carry no app id (id `windows_0_{uuid}`, no data or URLs); KWin's D-Bus `getWindowInfo(uuid)` names the window's `desktopFile` ("org.ticktock.Tidewatch"), and app results carry `applications:<desktop id>` as data, so the two can be paired. The host makes that one D-Bus call (it talks to KWin), the renderer and core do the rest.

**A context pie's target as a filter: not through KRunner.** A KRunner query is only a string (`RunnerContext` has no target, URL or MIME type). What KRunner offers is choosing *which runners* answer: single runner mode (`ResultsModel::singleRunner`, checked: "tide" with `krunner_services` alone returns only apps) and `RunnerManager::setAllowedRunners()`. So the target goes to the overlay, not to KRunner: the context pie hands over its own menu (menu model v1) and the target's name for the chip. The overlay searches that menu itself, every level, and lists it first (rule 2.48), then KRunner's results (to come with context pies: "Open with" for a file from its MIME type through KService, and KRunner limited to apps and settings while the chip is there). Backspace past the first letter removes the chip and the search covers every runner again. Built and tested in the core; no context pie exists yet to send one (tick-tock-context-pies).

Found on the way: **KWin 6.8.3 crashes in a headless session** (`EffectsHandler::startupAdded`, called from `XdgActivationV1Integration::requestToken`) when a window of an app with startup notification asks for an activation token. The test apps' desktop files set `StartupNotify=false`. To report upstream (KDE bug tracker) after a check against KWin master.

## Next

- Home pie in the menu model, the search overlay on `ResultsModel`, and Meta opening the home pie (branch `m3-home-search`).

## Open points

- See the release 1 plan, section 10, for design points this component touches.
- Placeholder names chosen at M0 by the integration session, not by a design document: CMake package `TickTockHomeSearch`, targets `TickTock::HomeSearchCore`, QML URI `org.ticktock.homesearch`. To confirm or rename before other projects depend on them.
- Toolchain minimums (CMake 3.24, Qt 6.8, KDE Frameworks 6.13) are the lowest that Debian 13 brings; whether release 1 needs lower or higher ones follows from the 6.6 LTS question (plan section 10).
- KRunner is a KDE Framework and pulls no Plasma package (Arch: kconfig, kcoreaddons, ki18n, kitemmodels, kwindowsystem), so the search overlay stays renderer code.

## Interface needs

- **Development images and CI (tick-tock-shell `ci/install-deps.sh`):** the overlay needs KRunner's headers: Arch `krunner` in the plasma-free profile (it pulls no Plasma package), Ubuntu `libkf6runner-dev`. The host needs KService and KIO: Ubuntu `libkf6service-dev libkf6kio-dev` (Arch has them with Plasma).
