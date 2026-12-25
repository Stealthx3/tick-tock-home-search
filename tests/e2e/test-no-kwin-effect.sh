#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The home pie opens with only its theme's own motion, not KWin's: KWin's
# "Scale" effect, on by default, grows every ordinary window from 80 % about
# its middle as it opens, and the pie's surface is the whole screen, so a pie
# near a corner slid in from the middle (maintainer decision, 2026-12-17).
# In a headless nested KWin with a test script of its own (kwin-kinds), which
# logs each window's kind and whether that effect animates it:
#   - the pie opened near a corner, opened again in the middle after a close,
#     and opened in another pie's place (SwapFromContext): every window of the
#     app KWin opens is a "utility" window that the effect leaves alone;
#   - the test's own window, an ordinary one, is animated: the script sees
#     what the effect sees;
#   - KWin keeps no utility window in its focus chain: when the virtual
#     desktop changes under the open pie, the pie asks for the keyboard back,
#     and Esc still closes it.
#
# Usage: test-no-kwin-effect.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <test window> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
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
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data/kwin/scripts"
chmod 700 "$home/runtime"
cp -r "$(dirname "$0")/kwin-kinds" "$home/data/kwin/scripts/tick-tock-kwin-kinds"
printf '[Plugins]\ntick-tock-kwin-kindsEnabled=true\n\n[Desktops]\nNumber=2\nRows=1\n' >"$home/config/kwinrc"

cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_CURRENT_DESKTOP 2>/dev/null
h="$TT_HOME"; r="$h/result"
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
# The app's windows KWin has opened so far (its warm-up at start shows the
# surface once too).
seen() { grep -c "tick-tock-kwin-kinds: pid=$pid " "$TT_KWINLOG"; }
# summon <name> <how...>: opens the pie; whether it is open, and whether KWin
# opened its window anew.
summon() {
    name=$1; shift; before=$(seen)
    call "$@"
    sleep 1
    echo "${name}_open=$(open)" >>"$r"
    echo "${name}_new=$([ "$(seen)" -gt "$before" ] && echo yes || echo no)" >>"$r"
    "$TT_FAKE" key 1 sleep 1500
}
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 \
    "$TT_APP" >"$h/app.log" 2>&1 &
pid=$!
echo "pid=$pid" >>"$r"
for _ in $(seq 1 120); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.ticktock.Home 2>/dev/null \
        | grep -q true && break
    sleep 0.25
done
sleep 1
# Near the bottom left corner of the 1280x800 screen; in the middle; in the
# place of a pie at the top right.
summon corner SummonAt int32:70 int32:730
summon middle SummonAt int32:640 int32:400
summon swap SwapFromContext int32:1210 int32:70 string:Test int32:150
# The virtual desktop changes under the open pie: KWin then focuses anew,
# from its focus chain, which holds no utility window. The pie asks for the
# keyboard back, so Esc still closes it.
desktop() { dbus-send --session --print-reply=literal --dest=org.kde.KWin /KWin org.kde.KWin.currentDesktop 2>/dev/null | awk '{print $NF}'; }
call SummonAt int32:640 int32:400
sleep 1
dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.setCurrentDesktop int32:2 >/dev/null 2>&1
sleep 0.5
echo "desktop_now=$(desktop)" >>"$r"
"$TT_FAKE" key 1 sleep 1500
echo "desktop_esc_closed=$([ "$(open)" = no ] && echo yes || echo no)" >>"$r"
# An ordinary window, which the effect animates.
"$TT_TESTWIN" "Tide tables" "$h/windows.log" org.ticktock.Tidewatch >>"$h/app.log" 2>&1 &
win=$!
sleep 2
echo "window=$(grep -c "tick-tock-kwin-kinds: pid=$win .*normal=true.* scaled=true" "$TT_KWINLOG")" >>"$r"
kill "$win" "$pid"
echo "ended=1" >>"$r"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$1" TT_QMLPATH="$2" TT_MATRIX="$3" TT_FAKE="$4" TT_TESTWIN="$5" TT_NOCORE="$6" TT_KWINLOG="$home/kwin.log" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 QT_FORCE_STDERR_LOGGING=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 120 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'ended=1' "the session did not come to its end"
check 'window=1' "KWin's test script did not see the test window as one the Scale effect animates"
check 'desktop_now=2' "the virtual desktop did not change under the open pie"
check 'desktop_esc_closed=yes' "after the virtual desktop changed under the open pie, Esc did not reach it"
for when in corner middle swap; do
    check "${when}_open=yes" "the pie did not open ($when)"
    check "${when}_new=yes" "KWin opened no window for the pie ($when)"
done
# Each window of the app KWin opened: a utility window, never animated.
lines=$(grep "tick-tock-kwin-kinds: $(grep -m1 '^pid=' "$r") " "$home/kwin.log")
echo "$lines" | sed 's/.*tick-tock-kwin-kinds: //' | sort | uniq -c
[ "$(echo "$lines" | grep -c 'normal=false dialog=false utility=true decorated=false scaled=false')" -ge 3 ] \
    && [ "$(echo "$lines" | grep -vc 'normal=false dialog=false utility=true decorated=false scaled=false')" = 0 ] \
    || { echo "FAIL: a window of the pie was not a utility window left alone by KWin's Scale effect"; failed=1; }
[ "$failed" = 0 ] && echo "PASS" || { grep -E 'tick-tock-kwin-kinds|js:' "$home/kwin.log" | tail -20; tail -20 "$home/app.log"; exit 1; }
