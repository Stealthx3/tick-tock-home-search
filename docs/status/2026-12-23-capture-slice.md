# 2026-12-23 · Capture in the home pie's Tools (feat/capture-slice)

**Status:** ready for review. The Timepiece's missing tools, line 16 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22): "a Capture slice in the home pie's Tools (Spectacle's region, window, screen, record)". Batch 7 of the missing tools; this part lives here, not in the Timepiece.

## What it does

- **Capture**, first in Apps ▸ Tools, where Spectacle is installed. It opens Region, Window, Screen, Record region and Record screen: Spectacle's own desktop actions (`RectangularRegionScreenShot`, `ActiveWindowScreenShot`, `FullScreenScreenShot`, `RecordRegion`, `RecordScreen`), the same Plasma's launcher offers for Spectacle.
- `app.launch` takes an optional `action`: one of the app's desktop actions, launched in its place (`KIO::ApplicationLauncherJob` on the `KServiceAction`). An action the app does not have is refused with a warning.
- Icons: Ember's `tt-screenshot`, `tt-windows`, `tt-desktop`, `tt-record`.
- Wording is PLACEHOLDER.

## Tests

- `core.homemenu` `captureInTools`: no Capture without Spectacle; with it, Capture first in Tools with its five actions; Spectacle itself stays in Tools.
- The core and host tests pass in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- **No picture yet:** the home pie is drawn by tick-tock-home, whose e2e I have not run in podman. Capture is a plain submenu of five slices, the engine's ordinary look. A picture from the Dell when it is back.
- A recording in progress shows through the Timepiece's screen sharing glyph (tick-tock-timepiece#198), when Spectacle records through PipeWire.
