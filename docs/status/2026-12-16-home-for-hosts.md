# 2026-12-16: the music control for other hosts of the home fan (in review, branch `home-for-hosts`)

**Asked** (integration): Music has to work in the fan opened from the clock, sharing code with this app where possible.

**Done.** The logic stays here; a host only shows it. New on `org.ticktock.Home`:

| | |
|---|---|
| `HostMenu() -> s` | The home menu as this app's own pie has it: Music as the music control, or as an action that stays. For a host whose `ControlHost` has a `mediaSource`. |
| `ActivateStaying(s path) -> s` | Runs a leaf of it. The answer comes once the action has run: empty, or why it didn't work, for the hub ("Elisa did not start"). Give the call a long time limit. No such choice: `InvalidArgs`. |
| `MenuItemChanged(s path, s item)` | A slice has changed: give both to the engine's `setItem()`. Sent only once someone has asked for `HostMenu()`. |

`Menu()` and `Activate()` are as they were, for hosts without a music control.

**Also:** "No music app installed" was cut short in the hub. It now says "No music app"; a screen reader still hears the long form.

**Pins:** the build outside `tick-tock-shell` now fetches the pie engine at `e40aa6b` (its #127: the music control, live items, staying actions) and the themes at `ed296a5`. The old pins did not know the music control, so CI could not build this.

**Tests:** `e2e.music`, `core.homemenu`.

**Next:** tick-tock-timepiece uses them.
