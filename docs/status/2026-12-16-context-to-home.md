# From a context pie to the home pie, in place (2026-12-16, branch `context-to-home`)

The approved motion study of the same name. Before, the context pie shrank and faded while the home pie grew in: for about a tenth of a second both were drawn through each other.

- **`SwapFromContext(x, y, targetName, foldMs)`** on `org.ticktock.Home` (`docs/status.md`, Interfaces): the home pie opens at once, takes its input, is not seen before the caller's slices have folded, and then unfolds its own from the hub. The answer comes when it is on the screen.
- **KWin's own effect.** KWin's "Scale" effect, on by default, also animates our overlays: it takes every undecorated normal window, and a layer surface with a scope KWin does not know is one. In a swap that drew a second, smaller pie over the disc. So a pie that takes another's place has the scope `utility`, which no effect of KWin's animates; every other opening is as before (see Open points).
- **Tests:** tick-tock-context-pies' `e2e.context` asks it as the caller. Recorded on the Dell with both real programs, three times: the disc never moves, and no picture shows both pies. The time from the click to the whole home pie is about 250 ms, as before.

Stands on the branch `search-ready-at-login`.

## Open points

- For the maintainer: KWin's effect grows and fades in every pie, on top of the theme's own opening, and the same at the close. Whether it should is a decision about how opening looks.
  Decided on 2026-12-17: not for our pies (`2026-12-17-pies-without-kwin-effect.md`).
