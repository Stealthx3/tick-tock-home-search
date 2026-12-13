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
# scaled down, unevenly).
#
# Usage: test-outputs.sh <tick-tock-home> <qml import path> <matrix> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there. Exit 77 (skipped) when
# kscreen-doctor is missing or cannot set the scales.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
APP="$1"; QMLPATH="$2"; MATRIX="$3"; NOCORE="$4"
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
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"
kscreen-doctor output.Virtual-0.scale.1 output.Virtual-0.position.0,72 output.Virtual-1.scale.1.25 output.Virtual-1.position.1600,0 >"$h/kscreen.log" 2>&1
sleep 2
kscreen-doctor -o 2>&1 | sed 's/\x1b\[[0-9;]*m//g' >"$h/outputs.txt"
grep -q "Scale: 1.25" "$h/outputs.txt" && echo "scales=set" >>"$r" || { echo "scales=not-set" >>"$r"; exit 0; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
summon() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAt int32:$1 int32:$2 >/dev/null 2>&1; }
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 \
    "$TT_APP" >"$h/app.log" 2>&1 &
pids="$pids $!"
for _ in $(seq 1 50); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.Home 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done
sleep 1
# On each output from a closed pie: the surface's output and scale, once the
# compositor's scale has arrived (up to 4 s), then closed again (Meta while
# open closes it) and its close motion over.
step() {
    summon "$2" "$3"
    for _ in $(seq 1 16); do [ "$(prop Surface)" = "$4" ] && break; sleep 0.25; done
    echo "$1=$(prop IsOpen),$(prop Surface)" >>"$r"
    summon "$2" "$3"
    for _ in $(seq 1 12); do [ "$(prop IsOpen)" = "boolean false" ] && break; sleep 0.25; done
    sleep 1
}
step first 700 500 "Virtual-0 1"
step second 2200 500 "Virtual-1 1.25"
step second_again 2200 500 "Virtual-1 1.25"
step first_again 700 500 "Virtual-0 1"
step second_last 2200 500 "Virtual-1 1.25"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_NOCORE="$NOCORE" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 180 dbus-run-session -- kwin_wayland --virtual --output-count 2 \
    --width 1600 --height 1200 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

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
grep 'surface is on\|home pie at' "$home/app.log" 2>/dev/null | sed 's/^/app: /'
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home/app.log" 2>/dev/null; exit 1; }
