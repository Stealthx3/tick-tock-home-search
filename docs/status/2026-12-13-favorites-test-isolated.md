# host.plasmafavorites: self-contained on Ubuntu 26.04 (2026-12-13, branch `favorites-test-isolated`)

Pins round 27 (tick-tock-shell#110) failed `tick-tock-home-search.host.plasmafavorites` on Ubuntu 26.04 (Plasma 6.6 LTS): `mapsToInstalledApps` and `readsTheLinkedFavorites` got "Compared lists have different sizes". The links were read right; KService found none of the test's own apps. Its log says why: `"applications.menu" not found`. Ubuntu's KService 6.24 builds its app list through the XDG menu, and the test's isolated config folders had none (the Dell's and Arch's newer KService did without).

- **Test:** it ships a minimal `applications.menu` in its own `XDG_CONFIG_DIRS` (every app included), unsets `XDG_MENU_PREFIX` so the environment's prefix (a Plasma session's `plasma-`) cannot pick another menu, and checks that its fixture apps are in KService's database before anything else. The default browser is the fixture's own, passed in, so the test no longer depends on mimeapps.list or a browser on the machine; a case with no browser checks that `preferred://browser` is left out.
- **plasmafavorites.h:** `favoriteAppIds` takes the default-browser lookup as a parameter (default `defaultBrowser()`, the preferred x-scheme-handler/http service, as before); the home app's behaviour is unchanged.
- **Checked** (the Dell was offline) in a throwaway `ubuntu:26.04` container with Ubuntu's own KF6 6.24, PlasmaActivitiesStats and Qt SQL packages, building `plasmafavorites.cpp` and the test (a stand-in for `appIdOf`), with `XDG_MENU_PREFIX=plasma-` set as in a session: main's test fails exactly as on CI (the same two functions, the same menu message); this branch passes 8/8.

## Open points

- The integration build's full run on Ubuntu 26.04 and Arch (CI) is the check of the rest.
