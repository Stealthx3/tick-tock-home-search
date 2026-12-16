# The first Meta after login is as quick as the rest (2026-12-15, branch `warm-first-summon`)

HS-13 ("the first Meta was more than 1.5 times slower than the next ones") failed in CI on Ubuntu 26.04 (pins round 26: 527 against 315 ms) and on Arch (round 29: 539 against 332 ms, 2 ms over the limit).

## Where the time goes

Each summon now logs it: "that summon: surface N ms, menu N ms, pie N ms, first frame drawn at N ms". HS-13's number ("N ms after Meta") ends before the first frame is drawn, so the check saw only part of it. Medians of eight starts, the first summon against the next three, main before this change:

| | logged | first frame drawn |
|---|---|---|
| Dell | 136 / 103 ms | 273 / 111 ms |
| Arch CI image on the Dell | 604 / 438 ms | 752 / 446 ms |

The logged extra is making the ring's items for the first time (pie 121 against 89 ms; Arch 586 against 418), not the menu (warm since HS-13) nor the window. The rest, about 150 ms, is the window's first surface and first drawing. Showing the window once, empty, helps only the frame (Dell 282 to 204 ms) and HS-13 not at all, so the ring itself is rehearsed.

## The warm-up

`warmUp()` in `src/host/homeapp/main.cpp`, after the home menu's prewarm, once per start:

- **The home menu is drawn once, out of sight, on the pie's own window**, which is then hidden and keeps its surface, its output's scale and what was drawn. It has a controller and a view of its own (`rehearse()` in Home.qml): the pie's state and everything bound to it (shortcuts, search, LastClose) stay untouched.
- **Nobody notices.** The surface takes no keyboard and has an empty input region, the ring's opacity (0.0018) rounds to nothing in 8 bits, its sounds are muted and it does not move. Screen readers are not told: the look is `inert`, and it announces nothing while the controller is `rehearsed` (tick-tock-themes#143). A capture taken during it is the same, pixel for pixel, as one from before. It is no open pie: the engine's `rehearsal` (tick-tock-pie-engine#121) keeps it off `org.ticktock.ActivePie`, which home's own KWin script, the context pies, the Timepiece, the Table and the menu bar script act on.
- **Any summon ends it at once** and opens the pie as ever. Nothing waits in place; without a frame in 5 s it is given up.
- **The output's scale** (#107): it waits, by timer, for the compositor's scale, so the first Meta on that output finds the surface at its scale and does not wait. It runs on the output in use, KWin's `activeOutputName`, where Meta would open the pie. Not on Plasma's primary output, as first planned: Qt does not know which that is on Wayland (`primaryScreen()` is the first output it was told of, and the first version of this warmed up the wrong one). A first Meta on another output still makes a surface there, with the ring's items warm (first frame at about 200 ms on the Dell).
- **Needs the engine's `PieController.rehearsal`.** With an engine without it there is no warm-up and home behaves as before; the log says "no warm-up: this engine has no rehearsal".

## Tests

- `e2e.home-search`: waits for the warm-up before the first Meta, as after a login, and checks the first frame drawn too (`a_first_frame`), with HS-13's own limit. HS-13's limit is unchanged.
- `e2e.warmup` (new): the rehearsal held on screen (`TICKTOCK_WARMUP_HOLD_MS`). The window under it keeps its focus and gets a click and a key; nothing counts as open; the one-pie name never has an owner; nothing is announced (with themes before #143 this fails: "Home" was); a summon in the middle opens the pie, with the keyboard.
- `e2e.outputs`: with the pointer on the 1.25 output at start, the warm-up is there, and the first summon after it is at 1.25 and waits for nothing. Its check that no pie opens at the whole-number scale 2, from #107, could not match any more, since the same PR changed the log line it reads; repaired.

## Results

Medians of eight starts, the first summon against the next three, with the engine of tick-tock-pie-engine#121:

| | logged before | logged after | first frame before | first frame after |
|---|---|---|---|---|
| Dell | 136 / 103 ms | 113 / 101 ms | 273 / 111 ms | 122 / 108 ms |
| Arch CI image on the Dell | 604 / 438 ms | 441 / 419 ms | 752 / 446 ms | 450 / 424 ms |

The worst single start's logged ratio in the Arch image went from 1.62 to 1.06. The warm-up takes about 0.25 s on the Dell and 0.5 s in the Arch image, a third of a second after start.

Tests (dell-slot; engine #121, themes at 2eb2c68 with #143's skip applied by hand): on the Dell 8/8 tests without a session, `e2e.warmup`, `e2e.outputs` and `e2e.home-search` (506 s; `a_first_meta=122,128,ok`, `a_first_frame=143,134,ok`); the same three e2e in the Arch CI image (`a_first_meta=442,429,ok`, `a_first_frame=470,446,ok`). `e2e.warmup` and `e2e.outputs` again on the Dell with both as merged (engine 6bfa3e5, themes 76eb7ba): passed, first frame 121 / 109 ms. With the engine as pinned in round 29 (no rehearsal) all three pass too and note the missing warm-up; the first frame there came at 335 against 126 ms. No coredumps.

## Open points

- This takes effect with the pins that have tick-tock-pie-engine#121 and tick-tock-themes#143. With the engine's alone, `e2e.warmup` fails on the announcement, as it should.
- A summon in the Arch CI image takes four times the host's on the same machine (418 against 89 ms for the ring's items), every time, not only the first. Not looked into here.
- Hand check on the workstation after a login: the first Meta as quick as the next; `journalctl --user -b | grep "tick-tock-home: \(warm\|that summon\)"`.
