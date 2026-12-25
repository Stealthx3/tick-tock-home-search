# The clipboard e2e's lost third copy (2026-12-25)

Branch `fix/clipboard-secret-race`. `e2e.clipboard` failed once on tick-tock-shell's Ubuntu 26.04 leg (Plasma 6.6, Qt 6.10.2, KF 6.24), in shell#156: `kept=2 secrets=0`, with no log line for the secret copy.

## Cause: the test's input, not the history

The copier's third copy never became the clipboard. KWin refused it:

1. Each `ticktock-home-fake-input` call is a new fake-input connection. While it is open, KWin's seat has a pointer; when it ends, the pointer goes away. The copier then binds a new `wl_pointer`, and KWin sends it an `enter` carrying the serial of the pointer's first enter (`pointer_bind_resource` in `src/wayland/pointer.cpp`). Here that serial is 3.
2. Sometimes that enter arrived between the key press and Qt's handling of the press. Qt copies with the newest input serial it has seen, so it called `set_selection(source, 3)` instead of the key's own serial.
3. KWin cancels a selection whose serial is older than the current one's (`updateSelection` in `src/wayland/seat.cpp`). Qt then destroyed the copy before, so the clipboard was empty.
4. tick-tock-home saw that empty clipboard and offered its newest copy again (`KeepAfterOwnerQuits`). It didn't log this, so its log had no line for the third copy.

Evidence: the test looped in podman on the CI's 26.04 image, with `WAYLAND_DEBUG=1` on the copier and on tick-tock-home.
- **Old harness:** 5 of 25 runs failed. In every failure, one copy's `set_selection` carried serial 3, after a `wl_pointer.enter(3, …)`, followed at once by `wl_data_source.cancelled()`. When that was copy 3, the result was CI's `kept=2 secrets=0`. When it was copy 2, the result was `kept=1 secrets=1`. No passing run had such a copy.
- **Fixed harness, same conditions:** 24 of 24 passed. 40 of 40 passed without debug output.

So the history misses nothing: it shows what KWin holds. A real session keeps its pointer, so its capabilities don't flap between a key press and the copy. Only a pointer device plugged in at that very moment could hit this.

## Changes

- `test-clipboard.sh`: the three presses of C go on one fake-input connection, after a 600 ms pause, so the pointer's enter comes before the first press. The new check `copies=owned 1,owned 2,owned 3,` names a refused copy as the test's own input fault.
- `copywindow.cpp`: a quarter second after each copy, the copier logs `owned <n>` or `refused <n>` (`QClipboard::ownsClipboard()`).
- `clipboardservice.cpp`: offering the newest copy again after the clipboard went empty is now logged: `clipboard: emptied by its owner; a text offered again`. It gives kinds only, never words. A refused or lost copy now shows up in the log.

With the old harness and the new copier, a caught run logged `refused 3` and the new home line, with `kept=2 secrets=0`.

## Open points

- KWin's enter with an old serial on a rebound `wl_pointer` could be raised upstream. A fresh serial there would have let the copy through.
