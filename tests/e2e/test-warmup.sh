#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The warm-up at start (HS-13, warmUp() in src/host/homeapp/main.cpp) goes
# unnoticed. In a headless nested KWin the home ring is rehearsed on the pie's
# window and held there (TICKTOCK_WARMUP_HOLD_MS): the window under it stays
# active and gets a click and a key, no pie counts as open (org.ticktock.
# ActivePie has no owner), nothing is announced to screen readers, and a summon in the middle of it opens the pie, with
# the keyboard. With an engine that has no rehearsal there is no warm-up to
# look at: said so, and passed.
#
# Usage: test-warmup.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <test window> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there, and a screenshot from before
# and from during the warm-up where spectacle is installed.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
APP="$1"; QMLPATH="$2"; MATRIX="$3"; FAKE="$4"; TESTWIN="$5"; NOCORE="$6"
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
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_CURRENT_DESKTOP 2>/dev/null
h="$TT_HOME"; r="$h/result"
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
owned() {
    dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner "string:$1" 2>/dev/null | awk '{print $NF}'
}
# Every owner the one-pie name ever gets.
dbus-monitor --session "type='signal',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.ticktock.ActivePie'" >"$h/activepie.txt" 2>/dev/null &
pids="$pids $!"
shot() { [ -n "$TT_SHOTS" ] && spectacle -b -n -f -o "$h/shot-$1.png" >/dev/null 2>&1; }
kbuildsycoca6 >/dev/null 2>&1
"$TT_TESTWIN" Under "$h/windows.log" >"$h/under.log" 2>&1 &
pids="$pids $!"
for _ in $(seq 1 40); do grep -q '^Under active' "$h/windows.log" 2>/dev/null && break; sleep 0.25; done
sleep 0.5
shot before
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 \
    TICKTOCK_WARMUP_HOLD_MS=20000 "$TT_APP" >"$h/app.log" 2>&1 &
pids="$pids $!"
for _ in $(seq 1 120); do grep -q 'ring drawn out of sight\|no warm-up:\|warmed up in' "$h/app.log" && break; sleep 0.25; done
grep -q 'no warm-up:' "$h/app.log" && { echo "engine=no-rehearsal" >>"$r"; exit 0; }
echo "held=$(grep -c 'ring drawn out of sight' "$h/app.log")" >>"$r"
# What a screen reader would be told (the look's own signal for tests).
echo "said=$(sed -n 's/.*ring drawn out of sight.*), //p' "$h/app.log" | head -n 1)" >>"$r"
sleep 0.5
shot during
echo "state=$(prop IsOpen),$(prop WindowVisible),$(prop ShortcutsBlocked),$(owned org.ticktock.ActivePie)" >>"$r"
"$TT_FAKE" move 640 400 sleep 200 click left sleep 300 type a sleep 500
echo "under=$(grep -c '^click Under' "$h/windows.log"),$(grep -c '^key a Under' "$h/windows.log"),$(grep -c '^Under inactive' "$h/windows.log")" >>"$r"
echo "still_held=$(grep -c 'warmed up in' "$h/app.log"),$(grep -c 'member=NameOwnerChanged.*' "$h/activepie.txt")" >>"$r"
# Meta in the middle of it: the pie, at once, with the keyboard (Esc closes it).
dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAt int32:640 int32:400 >/dev/null 2>&1
sleep 1.5
echo "summoned=$(prop IsOpen),$(prop WindowVisible),$(grep -c 'warmed up in [0-9]* ms (a summon)' "$h/app.log"),$(owned org.ticktock.ActivePie)" >>"$r"
"$TT_FAKE" key 1 sleep 1200
echo "closed=$(prop IsOpen),$(prop WindowVisible),$(prop LastClose)" >>"$r"
SESSION
chmod +x "$home/session.sh"

shots=""
[ -n "${TICKTOCK_TEST_KEEP:-}" ] && command -v spectacle >/dev/null 2>&1 && shots=1
TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" TT_NOCORE="$NOCORE" TT_SHOTS="$shots" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 150 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
grep -q '^engine=no-rehearsal$' "$r" 2>/dev/null && { echo "note: this pie engine has no rehearsal, so there is no warm-up to check"; exit 0; }
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'held=1' "the ring was not rehearsed at start"
check 'said=nothing announced' "the rehearsal was announced to screen readers (tick-tock-themes' ThemedLook skips it while the controller is \`rehearsed\`)"
check 'state=boolean false,boolean false,boolean false,false' "the rehearsal counts as an open pie (open, window, shortcuts blocked, org.ticktock.ActivePie owned)"
check 'under=1,1,0' "the window under the rehearsal did not keep its focus, its click and its key"
check 'still_held=0,0' "the rehearsal ended early, or org.ticktock.ActivePie had an owner during it"
check 'summoned=boolean true,boolean true,1,true' "a summon during the rehearsal did not open the pie"
check 'closed=boolean false,boolean false,cancelled' "Esc did not close the pie summoned during the rehearsal (it has no keyboard?)"
grep 'tick-tock-home:' "$home/app.log" 2>/dev/null | grep 'warm\|summon\|home pie' | sed 's/^/app: /'
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home/app.log" 2>/dev/null; exit 1; }
