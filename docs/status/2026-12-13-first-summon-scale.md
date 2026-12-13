# First pie at its output's scale, the caret on the text, the controls' input, Context's global point (2026-12-13, branch `first-summon-scale`)

Four reports from the maintainer's workstation (DP-3 at scale 1 at 0,72; DP-2 at 1.25 at 1920,0) on 0.1.0~20261213, after #103.

## The first pie after start was drawn at scale 2

The first summon logged "on DP-2 (device pixel ratio 2)"; later ones 1.25. A new Wayland surface on a 1.25 output is drawn at the output's whole-number scale (2) until the compositor's fractional scale arrives, about 100 ms later, and is scaled down meanwhile: a jagged first pie.

- **`showWindow()`** (main.cpp): for a new surface on an output scaled above 1, the summon waits for the compositor's scale before the pie opens: until the device pixel ratio has stopped changing for 30 ms (KWin sends 150, 120, 150 within a few ms), at most 250 ms. A surface already shown there has its scale and does not wait. The log: "a new surface on DP-2: waited N ms for the output's scale, device pixel ratio 1.25".
- **A changed scale:** `moveTo` also makes the surface anew when the output's geometry changed since it was shown (a new scale changes the logical size), so the next pie there takes the new scale.
- **e2e** (`e2e.outputs`): the first summon after start is on the 1.25 output; no "home pie at" line on that output may say ratio 2; and after kscreen-doctor sets that output to 1.5, the next pie there is at 1.5. Against the build before this change the same test fails ("a pie on the 1.25 output opened at the whole-number scale 2"); with it, it passes: the waits were 147 ms for the very first surface (the scene starting), then 29 to 40 ms; summons on a surface already shown do not wait.

## A gap between the last letter and the caret

The caret was the next item in the field's row, after the row's 6-pixel spacing (7.5 device pixels at 1.25). The query's text and the caret are now one box, the caret on the end of the drawn text (`contentWidth`, the field's width when the query is elided); the row keeps room for the caret as before.

- **Test** `renderer.overlay` `caretAtTheEndOfTheText`: for "kon", "WWW" and "iii", the caret is within 1 logical pixel of the text's advance, measured apart with the field's own font (QFontMetricsF). The same function runs again at QT_SCALE_FACTOR=1.25 (`renderer.caret-1.25`).

## The controls get the input in use

tick-tock-controls#78 gives the reel's momentum a threshold per input kind (mouse or touchpad 14 items/s, touch or pen 8). Home.qml now binds the ControlHost's `input` to the pie's input (`pieInput.input`), only where the controls have the property. Test hook `ControlInput`; the e2e reads "keyboard" for the reel opened from the keyboard.

## Context on two outputs

The journal showed "home pie at 1391,670 … on DP-2" and then "the Table's pie at 3311,670". The first is the pie's point on its output; Context sends the summon's global point, 3311,670, to the context pies and to the Table alike (`m_homePoint`, set from the KWin script's global point). The log now says both: the summon line adds "global x,y", and Context logs "asking for the context pie at x,y (global logical, DP-2)" and "asking the Table for its pie at x,y".

- **e2e** (`e2e.outputs`, now laid out as the workstation): Context from the home pie on the 1.25 output asks the context pies at 2400,500 over a window, and at 2401,500 over nothing, then the Table at 2401,500 (`ctx_window`, `ctx_nothing`).
- **The Table pie on the wrong screen is tick-tock-table's.** Its `showTablePieAt(gx, gy)` maps the global point to its own output rightly (`gx - Screen.virtualX`). But `openPie` shows the pie on a layer-shell `TablePieWindow` and only sets the window's `screen`. On Wayland a new surface's output follows the window's geometry, which stays at 0,0 on the first output (this repository's #103 found the same: with only setScreen the new surface went back to the first output). So on DP-2's Table the pie's surface opens on DP-3, at DP-2's local point: the wrong screen, far from the pointer. A right-click on DP-2's wallpaper would go the same way. The fix there is #103's: move the window's geometry to the screen (and LayerShellQt's own screen, 6.6 and later), and make the surface anew when the screen changes. Routed to tick-tock-table with this evidence.

## Dell

(dell-slot; integration build with this branch, tick-tock-controls at main.) 9/9 home-search tests, among them `renderer.caret-1.25`, and one home-search e2e run (503 s; first Meta 163 against 136 ms; `y_input=keyboard`, `y_more` and `k_table` as before). `e2e.outputs` passes in the workstation's layout: `ctx_window=1,0`, `ctx_nothing=1,1` (calls `ShowContextAt 2400 500`, `ShowContextAt 2401 500`, `ShowTablePieAt 2401 500`), the first pie on the 1.25 output after a 135 ms wait, later new surfaces after 31 and 41 ms, 1.5 after the scale change. No coredumps.

## Open points

- The context pies' "no window there" on the workstation: home sent the global point; whether a window was under it is for tick-tock-context-pies' lookup (it compares the point with KWin's frame geometries, in the same global logical space).
- Hand checks on the workstation: the first pie after login is even on DP-2; the caret sits on the last letter; Context over DP-2's wallpaper opens the Table pie there (after table's fix).
