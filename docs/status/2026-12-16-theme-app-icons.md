# Search draws apps with the theme's own icons (2026-12-16)

Search results, and the slices that fly into them, are drawn by `ThemeIcon` instead of `IconImage`.

Ember has icons of its own for apps (tick-tock-themes#152). An app without one looks as before, and "Ember's app icons" in Look and Sound turns them off here too.

Tested with tick-tock-themes#152: this repository's tests that touch these icons. Interface needs: none.
