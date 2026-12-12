# Apps from KDE's application menu (2026-12-12, branch `apps-from-kde-menu`)

Release 1 blocker from the maintainer's first Tick-Tock login with the .deb (pins round 25): Apps came up essentially empty ("home menu ready in 29 ms (3573 bytes)"), and the apps should come "from the same place the KDE home menu is".

- **Apps (All apps and the category rings) now come from KDE's menu tree**, as Kickoff reads it: `KServiceGroup::root()`, built by kbuildsycoca from `$XDG_MENU_PREFIX`applications.menu (plasma-applications.menu in a Plasma session) with kmenuedit's applications-kmenuedit.menu merged in. So hidden entries, OnlyShowIn and NotShowIn, kmenuedit's hides and excludes and what the menu leaves out match the launcher. `src/host/homeapp/kdemenu.h` (library `tick-tock-home-apps`). Recent and Favorites are unchanged.
- **Rings:** they stay the decision log's (Recent, All apps, Files, Internet, Office, Media, Games, Tools). Each app goes into the ring of the top-level menu folder it is filed under (Internet; Office, Education, Science; Multimedia, Graphics; Games; Development, System, Utilities, Help as Tools). So the menu's filing and kmenuedit's moves decide it. A folder the person made falls back to the app's categories (`App::menuFolder`, `appGroupOf`). Interpretation, not a design change: using the menu's own folders as the rings would replace the designed rings, which is the design documents' to decide.
- **Database:** reading the tree checks KService's database first (`ensureCacheValid`, as every query does). `KSycoca::databaseChanged` builds the menu again and logs it. A menu with no app falls back to every app KService knows, with a warning. With no app at all, `kbuildsycoca6` is asked once, as kded would. The log says what Apps holds whenever it changes: "Apps: N apps from KDE's menu (plasma-applications.menu)".
- **Tests:** `host.kdemenu`, an isolated XDG tree (its own menu with folders, a kmenuedit merge file, desktop files). Apps follows the menu: an app filed by name under Games is in Games though its category says Office. An app the menu does not file, one kmenuedit hides (local NoDisplay copy), one kmenuedit excludes, and one with OnlyShowIn=GNOME are all left out. The e2e records and checks where Apps came from (`a_apps`).
- **Dell** (dell-slot; integration build at shell 31df84a, pie-engine d7c4db7, input b825d84, themes b59cd87, controls cfbd8d7; `--no-tests=error`): 7/7, one e2e run. "Apps: 44 apps from KDE's menu" (KService's whole list was 71). Every slice and every KRunner comparison as before, no coredumps.

## On the cause at the maintainer's login

- KService's database file is named from the data directories (`XDG_DATA_HOME`, `XDG_DATA_DIRS`) and the locale, not `XDG_CONFIG_DIRS`. A new `ksycoca6_en_…` in the Tick-Tock session means its data directories differ from Plasma's (Plasma's had the flatpak and snap exports).
- A 29 ms first build means no database was built in-process then: a file with that name existed and listed (almost) no app. Every query rechecks the file, so the one kbuildsycoca wrote at 12:42 should show at the next summon after it. The new log line says so either way.
- Without the flatpak and snap exports in the session's `XDG_DATA_DIRS`, those apps are missing from Apps and from KRunner, and each first Tick-Tock login builds a database of its own. That is tick-tock-shell's session script.

## Open points

- tick-tock-shell: the Tick-Tock session's `XDG_DATA_DIRS` should carry what Plasma's has (flatpak and snap exports).
- Hand check: the first Tick-Tock login after an install. Apps holds what Kickoff holds; `journalctl --user -b | grep "tick-tock-home: Apps"` shows the count.
