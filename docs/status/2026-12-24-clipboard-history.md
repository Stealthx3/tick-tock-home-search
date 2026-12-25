# Clipboard history and the Meta+V reel (2026-12-24)

Branch `feat/clipboard-history`. Missing tools, line 15. The maintainer decided on 2026-12-23 that Tick-Tock keeps its own history (Klipper doesn't run in a Tick-Tock session), and answered the design note on 2026-12-24:
- picking an entry pastes it
- always a reel
- in memory only, 20 entries
- a file manager's file copies stay out

The design note and pictures are in the planning folder, `Clipboard-2026-12-23/`.

## Why here

`tick-tock-home` runs all session, so it sees every copy. It already takes the shell's global keys (`shortcutowner.cpp`): Meta+V joins Meta and Meta+T, taken from Klipper's `org.kde.klipper/show-on-mouse-pos` and given back on exit. It already shows reels with the More orbit. Context pies can open the reel later with one call (`ShowClipboardAt`), for example from the text pie's Paste.

## Done

- **Core** (`src/core/clipboardhistory.h`, standard library only):
  - the bounded history, newest first: an equal copy moves up, with caps per text, per image (bytes and sides), and in all (the oldest images go first)
  - removing and clearing, which overwrite the bytes before freeing them
  - the rim and hub names
  - the reel's menu: a root `reel` with `args.order: "kept"`, with entry ids `e<n>`, so no words of a copy are in a path or a log
  - the entry's pie: Paste; Paste as plain text, dimmed without HTML; Remove; Clear all as a `pull`
- **Host** (`src/host/homeapp/clipboardservice.h`):
  - Reads through KGuiAddons' `KSystemClipboard`, which uses KWin's data-control as Klipper does. Current KWin offers `ext_data_control_v1` to every client that isn't sandboxed.
  - Never kept:
    - a copy with `x-kde-passwordManagerHint` = `secret`
    - the primary selection
    - a list of local files, or `application/x-kde-cutselection`
    - our own offers, marked `application/x-ticktock-clipboard-history`
  - Thumbnails come from memory through the image provider `image://ticktock-clipboard/<id>`.
  - When the app that owned the copy quits, the newest copy is offered again (`KeepAfterOwnerQuits`).
- **Paste** (`fakekeys.cpp`): picking puts the copy on the clipboard and the selection. Once the pie's window is gone, Shift+Insert goes through KWin's `org_kde_kwin_fake_input`, on a Wayland connection of its own. That pastes the clipboard in Qt, GTK and browsers, and the selection (the same copy) in terminals. It is built only where plasma-wayland-protocols is found; otherwise picking only sets the clipboard.
- **Remove** reopens the reel where it was. **Clear all** is the pull past the rim.
- **Settings**: ticktockrc `[Clipboard]` in `homesettings.kcfg`:
  - `Enabled`
  - `MaxEntries` 20
  - `MaxTextBytes`, `MaxImageBytes`, `MaxTotalBytes`
  - `KeepImages`
  - `KeepAfterOwnerQuits`
  - `PasteOnPick`

  There is no settings page (the System Settings plan of 2026-12-23).
- **D-Bus**: `ShowClipboardAt`, `ClearClipboardHistory`, property `Clipboard` (counts only), and `GrabForTest` (only with `TICKTOCK_HOME_TEST_GRAB` set) for the end-to-end pictures.
- **KWin script**: a second shortcut, `tick-tock-clipboard` (Meta+V).
- **Home.qml**: `summonClipboard()`, and the More orbit on the clipboard reel opens the entry's pie. Typing doesn't start a search over the clipboard.
- Nothing copied is ever logged: the log gives kinds, counts and sizes.

## Tests

- `core.clipboardhistory`: 10 functions.
- `host.clipboardservice`: offscreen, on the process's own clipboard. Covers secrets, selection, file lists, images and thumbnails, offering again, plain text, the owner quitting, the settings and the bounds. A message handler fails the test if a marker string ever reaches a message.
- `e2e.clipboard`: nested headless KWin with a copier window (`tests/e2e/copywindow.cpp`), which logs only whether a paste matched. It checks:
  - two copies kept and the secret skipped
  - the reel opens
  - Down and Enter paste the older copy into the copier with Shift+Insert through fake input
  - the More orbit opens the entry's pie
  - Clear empties the history, and the empty hub closes with Esc
  - the app's log never carries the words
- All 47 home-search and controls tests pass in the whole-shell podman build (Arch image), `e2e.home-search` included: its shortcut checks now list Meta+V (ours) and Klipper's action.

## Needs

- tick-tock-controls#117 (the reel's kept order, the hub's description line, `image://` icons). With an older controls, the reel sorts A to Z and the hub says Open.

## Open points

- The paste waits 120 ms after the window hides (PLACEHOLDER).
- Remove reopens the reel at the newest entry, not the next one.
- The words (ages, "Nothing copied yet") are English, like the rest of home's labels.
- Not tried on the Dell yet (no route). A hand check there: KeePassXC's copy is skipped; a paste into Konsole, Kate and Firefox works.
