# Calculator answers in the fixed-width font (2026-12-26, branch `feat/font-plates`)

Ember's font set (tick-tock-themes `docs/fonts.md`). The maintainer decided on 2026-12-26 that Tick-Tock's own fixed-width text follows Plasma's fixed-width font.

## Done

- **Search overlay:** an answer row (a calculation) is in `SystemFonts.fixed` (org.ticktock.themes; Ember: IBM Plex Mono) at its weight, 600, not fontconfig's "monospace".

## Open points

None.

## Interface needs

- Needs tick-tock-themes with `SystemFonts` (the font-plates PR there).
