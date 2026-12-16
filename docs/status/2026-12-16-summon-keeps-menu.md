# The home pie comes sooner: what has not changed is kept (2026-12-16, branch `summon-keeps-menu`)

Each summon read every installed app and System Settings page again, wrote the whole menu as JSON, and had the search read that JSON again, also when nothing had changed.

- **Installed apps and settings pages** (`InstalledApps`, `src/host/homeapp/kdemenu.h`) are kept until KService's database is written again or the icon theme changes. The database is checked at every summon, as before, so an app that was installed, removed or edited is there at the next one. One written less than 2 s ago is not relied on. An app whose icon was missing is looked up again each time, since an installer may write the icon last.
- **The menu's text** (`MenuDocument`) is written again only when the menu is another one. The whole menu is still built and compared at each summon, so favorites, recent apps, the person's arrangement, power actions and Music are as live as before.
- **After a pie closes,** 3 s later and with no pie open, the next menu is prepared, so what was just launched is already in Recent.
- New link: KF6 CoreAddons for the host, which KIO needs anyway.

**Measured** on the Dell (Intel GPU, 3440x1440 at 1.25 and 120 Hz, 200 apps, six runs each, old and new by turns), medians, from the summon to the first frame:

| | before | after |
|---|---|---|
| The first summon of a session | 73 ms | 57 ms |
| Again, nothing changed | 55 ms | 46 ms |
| After the favorites changed | 82 ms | 72 ms |
| Again after that | 57 ms | 49 ms |

Building the menu takes 4 to 12 ms instead of 16 to 24. The motion itself is as it was.

**Tests:** `host.kdemenu` `installedAppsAreKept` (installed, edited, removed, an icon that comes late, nothing read twice). All 12 tests in the Ubuntu image with every component's `main`, `e2e.home-search` among them (487 s).

## Open points

- A settings page installed without a desktop file of its own would be seen only when the database changes or at the next login. KDE's all have one.
- What is left of a summon: the engine reads and checks the menu (4 ms), the look makes the slices (about 18 ms), and the window's first frame.
