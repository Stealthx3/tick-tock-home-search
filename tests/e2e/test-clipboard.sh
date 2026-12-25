#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tick-Tock's clipboard history and the Meta+V reel, in a headless nested
# KWin: copies an app makes are kept through KWin's data-control (the app
# need not have the focus later), a password manager's secret is not, the
# reel opens newest first, Down and Enter pick the older copy, and it is
# pasted into the app with Shift+Insert through KWin's fake input. Clearing
# leaves the hub alone. Nothing copied may reach tick-tock-home's log.
#
# The copies are made-up words, and the copier logs only whether the paste
# matched (tests/e2e/copywindow.cpp).
#
# Usage: test-clipboard.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <copier> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there, and pictures of the reel.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; mkdir -p "$home"
    [ -z "$(ls -A "$home")" ] || { echo "$home is not empty"; exit 1; }
else
    home=$(mktemp -d)
fi
group="$home/session.pgid"
finish() {
    kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null
    [ -n "${TICKTOCK_TEST_KEEP:-}" ] || rm -rf "${home:?}"
}
trap finish EXIT
trap 'exit 143' INT TERM
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data"
chmod 700 "$home/runtime"

cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_CURRENT_DESKTOP 2>/dev/null
h="$TT_HOME"; r="$h/result"; w="$h/copier.log"
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 900000 &
input_holder=$!
trap 'kill $input_holder 2>/dev/null' EXIT
call() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home "org.ticktock.Home.$@" >/dev/null 2>&1; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
open() { [ "$(prop IsOpen)" = "boolean true" ] && echo yes || echo no; }
waitopen() { # <yes|no>: up to 15 s
    for _ in $(seq 1 150); do
        [ "$(open)" = "$1" ] && return 0
        sleep 0.1
    done
    return 1
}
waitlog() { # <line>: up to 15 s
    for _ in $(seq 1 150); do
        grep -qx "$1" "$w" 2>/dev/null && return 0
        sleep 0.1
    done
    return 1
}
shot() { [ -n "$TT_KEEP" ] && sleep 1 && call GrabForTest "string:$h/$1.png"; }
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 TICKTOCK_HOME_TEST_GRAB=1 \
    "$TT_APP" >"$h/app.log" 2>&1 &
pid=$!
for _ in $(seq 1 120); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.ticktock.Home 2>/dev/null \
        | grep -q true && break
    sleep 0.25
done
sleep 1
# The copier copies three times: two words, then a secret.
"$TT_COPIER" "$w" "tt older words" "tt older words" "tt newer words" "secret:tt hidden words" >>"$h/copier-app.log" 2>&1 &
copier=$!
waitlog active && echo "copier_active=yes" >>"$r"
# Three presses of C on one fake-input connection, after a pause. Each
# connection adds a pointer to the seat and its end takes it away; the
# copier's new wl_pointer then gets an enter with the serial of the
# pointer's first enter (KWin's pointer_bind_resource), older than the
# current copy's. When that enter came between a press and Qt's handling of
# it, Qt copied with it, KWin cancelled the copy as stale, and the copy
# before it was gone too: the history saw an empty clipboard, not the copy
# (the round 44 flake). The pause lets the enter come before the first press.
# The session's held device (above) now keeps the pointer for good; the one
# connection and the pause stay as a second guard.
"$TT_FAKE" sleep 600 key 46 sleep 400 key 46 sleep 400 key 46 sleep 400 # C, C, C
waitlog "copied 3"
waitlog "owned 3" || waitlog "refused 3"
echo "copies=$(grep -o '^owned [0-9]*\|^refused [0-9]*' "$w" | tr '\n' ',')" >>"$r"
sleep 1
echo "kept=$(prop Clipboard | grep -o 'kept=[0-9]* secrets=[0-9]* files=[0-9]*')" >>"$r"
# Meta+V's call: the reel, newest at the marker.
call ShowClipboardAt int32:640 int32:400
waitopen yes
sleep 1
echo "open=$(open)" >>"$r"
echo "control=$(prop Control)" >>"$r"
shot clipboard-reel
# Down: the older copy; Enter picks it, and it is pasted into the copier.
"$TT_FAKE" key 108 sleep 600
shot clipboard-reel-older
"$TT_FAKE" key 28 sleep 300
waitopen no
waitlog "paste match" && echo "pasted=match" >>"$r"
grep -qx "paste other" "$w" && echo "pasted=other" >>"$r"
echo "after_paste=$(prop Clipboard | grep -o 'kept=[0-9]*')" >>"$r"
# More: the marked copy's own pie (Paste, Paste as plain text, Remove, and
# Clear all pulled past the rim), at the reel's More orbit.
call ShowClipboardAt int32:640 int32:400
waitopen yes
sleep 1
more=$(prop ReelMore | sed 's/^string *//; s/"//g')
echo "more_at=$more" >>"$h/more.log"
# shellcheck disable=SC2086
"$TT_FAKE" move $more sleep 200 click left sleep 800
echo "entry_open=$(open)" >>"$r"
echo "entry_control=$(prop Control)" >>"$r"
echo "entry_hub=$(prop HubDescription | sed 's/^string *//')" >>"$h/more.log"
shot clipboard-entry-pie
"$TT_FAKE" key 1 sleep 500
waitopen no
# Cleared: Meta+V shows the hub alone, and Esc closes it.
call ClearClipboardHistory
echo "cleared=$(prop Clipboard | grep -o 'kept=[0-9]*')" >>"$r"
call ShowClipboardAt int32:640 int32:400
waitopen yes
echo "empty_open=$(open)" >>"$r"
shot clipboard-empty
"$TT_FAKE" key 1 sleep 500
waitopen no
echo "empty_closed=$([ "$(open)" = no ] && echo yes || echo no)" >>"$r"
kill "$copier" "$pid"
sleep 0.5
# Nothing copied reached the log.
if grep -q "tt older words\|tt newer words\|tt hidden words" "$h/app.log"; then
    echo "log=leaks" >>"$r"
else
    echo "log=clean" >>"$r"
fi
echo "ended=1" >>"$r"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$1" TT_QMLPATH="$2" TT_MATRIX="$3" TT_FAKE="$4" TT_COPIER="$5" TT_NOCORE="$6" TT_KEEP="${TICKTOCK_TEST_KEEP:-}" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 QT_FORCE_STDERR_LOGGING=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 150 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'ended=1' "the session did not come to its end"
check 'copier_active=yes' "the copier window never became active"
check 'copies=owned 1,owned 2,owned 3,' "KWin did not take each of the copier's three copies (the test's input, not the history)"
check 'kept=kept=2 secrets=1 files=0' "the history did not keep the two copies and skip the secret"
check 'open=yes' "Meta+V's call did not open the reel"
check 'control=reel' "the clipboard did not open as a reel"
check 'pasted=match' "picking the older copy did not paste it into the window"
check 'after_paste=kept=2' "pasting changed how many copies are kept"
check 'entry_open=yes' "the reel's More orbit did not open the copy's own pie"
check 'entry_control=' "the copy's own pie opened as a control, not a pie"
check 'cleared=kept=0' "ClearClipboardHistory did not clear the history"
check 'empty_open=yes' "with nothing kept, Meta+V's call did not open the hub"
check 'empty_closed=yes' "Esc did not close the empty hub"
check 'log=clean' "copied text reached tick-tock-home's log"
[ "$failed" = 0 ] && echo "PASS" || { cat "$home/copier.log"; grep -i clipboard "$home/app.log" | tail -20; exit 1; }
