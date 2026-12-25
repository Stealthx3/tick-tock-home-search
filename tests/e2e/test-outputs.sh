#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The home pie on two outputs of different scale, as on the maintainer's
# workstation (a 1.0 screen at 0,72 and a 1.25 one beside it), in a headless
# nested KWin (kwin_wayland --virtual --output-count 2, scales set with
# kscreen-doctor). Each summon, from a closed pie, must put the pie's surface
# on the output under the point, at that output's scale: device pixel ratio 1
# on the first, 1.25 (wp_fractional_scale_v1's 150) on the second, and 1 again
# back on the first (a surface reused across outputs kept 1.25 there and was
# scaled down, unevenly). The first pie after start, on the 1.25 output, opens
# at 1.25 (it no longer draws at the whole-number scale 2 first), and after the
# output's scale changes to 1.5 the pie there is at 1.5.
#
# Context on the 1.25 output sends the global logical point: to the context
# pies, and, where they have nothing, to the Table (ShowTablePieAt), both
# stood in for by ticktock-home-fake-windows. The layout is the maintainer's
# workstation's: the 1.0 output at 0,72, the 1.25 one at 1920,0.
#
# Usage: test-outputs.sh <tick-tock-home> <qml import path> <matrix> <no-core library> <fake windows> <fake input>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there. Exit 77 (skipped) when
# kscreen-doctor is missing or cannot set the scales.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
APP="$1"; QMLPATH="$2"; MATRIX="$3"; NOCORE="$4"; FAKEWINDOWS="$5"; FAKE="$6"
command -v kscreen-doctor >/dev/null 2>&1 || { echo "SKIP: kscreen-doctor is not installed"; exit 77; }
if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d)
fi
group="$home/session.pgid"
finish() {
    kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null
    [ -n "${TICKTOCK_TEST_KEEP:-}" ] || rm -rf "$home"
}
trap finish EXIT
trap 'exit 143' INT TERM
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data"
chmod 700 "$home/runtime"

cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
pids=""
trap 'kill $pids 2>/dev/null' EXIT
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 900000 &
pids="$pids $!"
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"
kscreen-doctor output.Virtual-0.scale.1 output.Virtual-0.position.0,72 output.Virtual-1.scale.1.25 output.Virtual-1.position.1920,0 >"$h/kscreen.log" 2>&1
sleep 2
kscreen-doctor -o 2>&1 | sed 's/\x1b\[[0-9;]*m//g' >"$h/outputs.txt"
grep -q "Scale: 1.25" "$h/outputs.txt" && echo "scales=set" >>"$r" || { echo "scales=not-set" >>"$r"; exit 0; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
summon() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAt int32:$1 int32:$2 >/dev/null 2>&1; }
activate() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.Activate "string:$1" >/dev/null 2>&1; }
# The context pies (nothing at x = 2401) and the Table, stood in for.
TT_FAKE_NO_CONTEXT_X=2401 "$TT_FAKEWINDOWS" "$h/calls.log" >"$h/fakewindows.log" 2>&1 &
pids="$pids $!"
"$TT_FAKEWINDOWS" --table "$h/calls.log" >/dev/null 2>&1 &
pids="$pids $!"
# start <log>: the app, up to its name on the bus.
start() {
    LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 \
        "$TT_APP" >"$1" 2>&1 &
    app_pid=$!
    pids="$pids $app_pid"
    for _ in $(seq 1 50); do
        dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
            string:org.ticktock.Home 2>/dev/null | grep -q 'boolean true' && break
        sleep 0.2
    done
}
start "$h/app.log"
sleep 1
# On each output from a closed pie: the surface's output and scale, once the
# compositor's scale has arrived (up to 4 s; it should be there at once), then closed again (Meta while
# open closes it) and its close motion over.
step() {
    summon "$2" "$3"
    for _ in $(seq 1 16); do [ "$(prop Surface)" = "$4" ] && break; sleep 0.25; done
    echo "$1=$(prop IsOpen),$(prop Surface)" >>"$r"
    summon "$2" "$3"
    for _ in $(seq 1 12); do [ "$(prop IsOpen)" = "boolean false" ] && break; sleep 0.25; done
    sleep 1
}
# The first summon after start, on the 1.25 output: at its scale at once, not
# polled (the first frame waits for the compositor's scale, showWindow()).
summon 2400 500
echo "start_second=$(prop Surface),$(prop IsOpen)" >>"$r"
summon 2400 500
for _ in $(seq 1 12); do [ "$(prop IsOpen)" = "boolean false" ] && break; sleep 0.25; done
sleep 1
step first 700 500 "Virtual-0 1"
step second 2400 500 "Virtual-1 1.25"
step second_again 2400 500 "Virtual-1 1.25"
step first_again 700 500 "Virtual-0 1"
step second_last 2400 500 "Virtual-1 1.25"
# Context from the home pie on the 1.25 output: over a window (the stand-in has
# one at 2400) and over nothing (2401), the global logical point both times.
for x in 2400 2401; do
    summon $x 500
    for _ in $(seq 1 16); do [ "$(prop IsOpen)" = "boolean true" ] && break; sleep 0.25; done
    activate context
    sleep 1.5
    for _ in $(seq 1 12); do [ "$(prop IsOpen)" = "boolean false" ] && break; sleep 0.25; done
    sleep 0.5
done
echo "ctx_window=$(grep -c '^ShowContextAt 2400 500 ' "$h/calls.log"),$(grep -c '^ShowTablePieAt 2400 ' "$h/calls.log")" >>"$r"
echo "ctx_nothing=$(grep -c '^ShowContextAt 2401 500 ' "$h/calls.log"),$(grep -c '^ShowTablePieAt 2401 500$' "$h/calls.log")" >>"$r"
# The 1.25 output becomes 1.5 while the app runs: the next pie there is at 1.5
# (a surface made for the old scale would keep it).
kscreen-doctor output.Virtual-1.scale.1.5 >>"$h/kscreen.log" 2>&1
sleep 2
step rescaled 2400 500 "Virtual-1 1.5"
# The app starts with the pointer on the 1.25 output, as at a login there, and
# the first summon comes after the warm-up (HS-13): the surface is there with
# its scale, so that summon waits for nothing.
kill "$app_pid"; wait "$app_pid" 2>/dev/null
kscreen-doctor output.Virtual-1.scale.1.25 >>"$h/kscreen.log" 2>&1
sleep 2
"$TT_FAKE" move 2400 500 sleep 300
start "$h/app-warm.log"
for _ in $(seq 1 60); do grep -q 'warmed up in\|no warm-up:' "$h/app-warm.log" && break; sleep 0.25; done
summon 2400 500
echo "warm=$(prop Surface),$(prop IsOpen),$(grep -c 'drawn out of sight on Virtual-1 (device pixel ratio 1.25)' "$h/app-warm.log"),$(grep -c 'a new surface' "$h/app-warm.log")" >>"$r"
sleep 1
summon 2400 500
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_NOCORE="$NOCORE" TT_FAKEWINDOWS="$FAKEWINDOWS" TT_FAKE="$FAKE" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 180 dbus-run-session -- kwin_wayland --virtual --output-count 2 \
    --width 1920 --height 1080 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
grep -q '^scales=not-set' "$r" 2>/dev/null && { echo "SKIP: kscreen-doctor could not set the outputs' scales"; cat "$home/kscreen.log"; exit 77; }
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'first=boolean true,Virtual-0 1' "the pie on the 1.0 output is not there at device pixel ratio 1"
check 'second=boolean true,Virtual-1 1.25' "the pie on the 1.25 output is not there at device pixel ratio 1.25"
check 'second_again=boolean true,Virtual-1 1.25' "the pie summoned again on the 1.25 output is not there at 1.25"
check 'first_again=boolean true,Virtual-0 1' "back on the 1.0 output the pie is not at device pixel ratio 1 (a surface kept the other output's scale)"
check 'second_last=boolean true,Virtual-1 1.25' "the pie back on the 1.25 output is not there at 1.25"
check 'start_second=Virtual-1 1.25,boolean true' "the first pie after start, on the 1.25 output, was not at 1.25 when it opened"
check 'ctx_window=1,0' "Context on the 1.25 output did not ask the context pies at the global point 2400,500 (or asked the Table over a window)"
check 'ctx_nothing=1,1' "Context over nothing on the 1.25 output did not ask the context pies, then the Table, at the global point 2401,500"
if grep -q 'no warm-up:' "$home/app-warm.log" 2>/dev/null; then
    echo "note: this pie engine has no rehearsal, so no warm-up on the 1.25 output to check"
else
    check 'warm=Virtual-1 1.25,boolean true,1,0' "with the pointer on the 1.25 output at start, the warm-up did not leave the pie's surface there at its scale"
    sed -n '/warm\|a new surface\|home pie at\|that summon/s/^/warm: /p' "$home/app-warm.log"
fi
check 'rescaled=boolean true,Virtual-1 1.5' "after the output's scale changed to 1.5, the pie there was not at 1.5"
# No pie opened before its output's scale was there (the summon's own line).
grep 'home pie at' "$home/app.log" 2>/dev/null | grep -q 'on Virtual-1 (device pixel ratio 2;' && { echo "FAIL: a pie on the 1.25 output opened at the whole-number scale 2"; failed=1; }
cat "$home/calls.log" 2>/dev/null | sed 's/^/call: /'
grep 'surface is on\|home pie at\|Context:\|a new surface\|that summon\|warm' "$home/app.log" 2>/dev/null | sed 's/^/app: /'
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home/app.log" 2>/dev/null; exit 1; }
