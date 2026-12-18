# The home pie's own slices draw the artbook's glyphs (2026-12-18, branch `feat/artbook-glyphs`)

The maintainer saw Breeze's icons in the home pie's Apps level (Internet, Office, Media, Games, Tools and All apps), also in the clock's home fan, which is the same menu. Artbook edition 5.17 draws a glyph for each of them (p. 18, "Apps", "Power actions", "Settings"), and tick-tock-themes now has them all (its `docs/icons.md`).

- **Apps:** All apps `tt-apps`, Internet `tt-web`, Office `tt-office`, Media `tt-play`, Games `tt-gamepad`, Tools `tt-tools` (Recent and Files were already Ember's).
- **Power actions:** Lock `tt-lockscreen`, Log out `tt-logout`, Sleep `tt-sleep`, Hibernate `tt-hibernate`, Restart `tt-restart`, Shut down `tt-power`.
- **Settings:** Network `tt-wifi`, Display `tt-tv`, Sound `tt-volume`, Appearance `tt-brush`, Input `tt-keyboard`, Shell `tt-home`, All settings `tt-settings`.
- **A search result's Open** is the icon set's Open, `tt-open`.
- **Test:** `core.homemenu` `everyHomeSliceIsAnArtbookGlyph`: the top level, Apps, Power actions and Settings ask only for `tt-` names, present or dimmed.

## Interface needs

tick-tock-themes' artbook glyphs pull request first: until it is installed, the new names (`tt-office`, `tt-tools`, the power glyphs) draw nothing and the slices show their labels (rule 1.14).
