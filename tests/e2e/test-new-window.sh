#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A window that opens while the home pie is up, in a headless nested KWin.
# KWin activates the new window, keyboard and all (its focus stealing
# prevention lets a new window have the focus). The pie takes the keyboard
# back: Esc still closes it, the new window gets no key, and once the pie is
# closed the new window is active again. The pie is summoned over D-Bus, so
# the app has had no press or key of its own, as when a shortcut summons it:
# QWindow::requestActivate() then asked KWin for nothing (round 34).
#
# That KWin activated the window is read from the pie, which logs the loss
# and asks for the keyboard back. The window itself may never say so: the pie
# has the keyboard back within about a millisecond, and Qt makes a window
# active only after a round trip to KWin. A window that does not run in that
# time (a loaded machine) reads the activation and its end at once and
# reports neither (round 35, the Ubuntu 26.04 CI leg).
#
# KWin activates a full-screen overlay surface without a token from Plasma
# 6.6 on; with an older KWin the test says so and skips (exit 77).
#
# Usage: test-new-window.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <test window> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
kwin=$(kwin_wayland --version 2>/dev/null | awk '{print $2}')
if [ "$(printf '%s\n6.6\n' "$kwin" | sort -V | head -n 1)" != 6.6 ]; then
    echo "skip: KWin $kwin is older than 6.6, which activates an overlay surface without a token"
    exit 77
fi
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
h="$TT_HOME"; r="$h/result"; w="$h/windows.log"
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 900000 &
input_holder=$!
trap 'kill $input_holder 2>/dev/null' EXIT
call() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home "org.ticktock.Home.$@" >/dev/null 2>&1; }
open() { dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
    string:org.ticktock.Home string:IsOpen 2>/dev/null | grep -q true && echo yes || echo no; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
haskeyboard() { # up to 15 s
    for _ in $(seq 1 150); do
        [ "$(prop HasKeyboard)" = "boolean true" ] && return 0
        sleep 0.1
    done
    return 1
}
losses() { grep -c "the open pie lost the keyboard" "$h/app.log"; }
waitopen() { # <yes|no>: up to 15 s
    for _ in $(seq 1 150); do
        [ "$(open)" = "$1" ] && return 0
        sleep 0.1
    done
    return 1
}
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 \
    "$TT_APP" >"$h/app.log" 2>&1 &
pid=$!
for _ in $(seq 1 120); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.ticktock.Home 2>/dev/null \
        | grep -q true && break
    sleep 0.25
done
sleep 1
# The pie, summoned with no input of the app's own.
call SummonAt int32:640 int32:400
waitopen yes
sleep 1
echo "open=$(open)" >>"$r"
haskeyboard && echo "pie_keyboard=yes" >>"$r"
before=$(losses)
# A window opens: KWin activates it, and the pie loses the keyboard.
"$TT_TESTWIN" New "$w" >>"$h/app.log" 2>&1 &
win=$!
for _ in $(seq 1 150); do
    [ "$(losses)" -gt "$before" ] && { echo "new_activated=yes" >>"$r"; break; }
    sleep 0.1
done
# The pie takes the keyboard back.
haskeyboard
sleep 0.5
"$TT_FAKE" key 1 sleep 500
waitopen no
echo "esc_closed=$([ "$(open)" = no ] && echo yes || echo no)" >>"$r"
# Closed, the pie hands the activation back to the window.
for _ in $(seq 1 150); do
    [ "$(tail -n 1 "$w" | awk '{print $1, $2}')" = "New active" ] && break
    sleep 0.1
done
echo "new_keys=$(grep -c '^key ' "$w")" >>"$r"
echo "new_last=$(tail -n 1 "$w" | awk '{print $1, $2}')" >>"$r"
kill "$win" "$pid"
echo "ended=1" >>"$r"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$1" TT_QMLPATH="$2" TT_MATRIX="$3" TT_FAKE="$4" TT_TESTWIN="$5" TT_NOCORE="$6" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 QT_FORCE_STDERR_LOGGING=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 120 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'ended=1' "the session did not come to its end"
check 'open=yes' "the pie did not open"
check 'pie_keyboard=yes' "the open pie did not have the keyboard before the window opened"
check 'new_activated=yes' "KWin did not activate the new window: the test tests nothing"
check 'esc_closed=yes' "after a window opened under the open pie, Esc did not reach the pie"
check 'new_keys=0' "a key typed while the pie was open reached the new window"
check 'new_last=New active' "the new window was not active after the pie closed"
[ "$failed" = 0 ] && echo "PASS" || { cat "$home/windows.log"; tail -20 "$home/app.log"; exit 1; }
