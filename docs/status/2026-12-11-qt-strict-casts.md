# Strict string casts, config notifications, per-PR status files (2026-12-11, branch `qt-strict-casts`)

The three cross-repo follow-ups from the integration session after pins round 22.

- **QT_NO_CAST_FROM_ASCII, QT_NO_CAST_TO_ASCII and QT_NO_URL_CAST_FROM_STRING** are now defined in the top-level `CMakeLists.txt` for every target of this project, tests and the probe included, after the pie engine is fetched (the engine's own code is held to them by its project). No code needed fixing. ECM's KDECompilerSettings (level 6.13) already passed all three, on Arch in this project's own build and in tick-tock-shell's, so home-search has been built under them all along. The explicit line keeps it that way whatever ECM's level or version does. Checked on the Dell (integration build at pins round 22): every hand-written home-search source compiles with all three. Only Qt's generated files (rcc, qmlcache, type registrations) do not.
- **Settings changes whose notification is lost (table#117): n/a.** Nothing in home-search watches ticktockrc or krunnerrc with a KConfigWatcher. The host rereads ticktockrc [Home] and [Layouts] at every summon (`environment()` in `src/host/homeapp/main.cpp`), and the remembered zoom is read by the engine when a pie opens. The e2e writes ticktockrc directly, without kwriteconfig6 or `--notify`, before the summon that must see it. KRunner's own configuration (krunnerrc) is read by KRunner's `ResultsModel`, not by this project.
- **Status files:** from this PR on, each PR adds its own entry in `docs/status/<date>-<branch>.md`. `docs/status.md` keeps its older sections as they were. Its top section says "in review" for #94 to #96; all three are merged.

## Dell check

Integration build at pins round 22 (shell eff8aa3, pie-engine bbe161d, input dc5dd8d, themes 74d702e, controls 91852de), headless nested KWin, `ctest -R home-search --no-tests=error`: 6/6 passed, one e2e test run (`e2e.home-search`, 490 s; its session 485 s). Every comparison with KRunner `yes,yes`, every slice from mouse, keys and touch as before, the four intended crashes with no core (`v_crashes=4,4,4`, no coredumpctl entry), nothing left running.

## Next

Nothing open from these three. The open points and interface needs in `docs/status.md` stand.
