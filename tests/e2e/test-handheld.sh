#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The home pie with a PC handheld's rows of the input matrix (tick-tock-input,
# matrix format 16), in a headless nested KWin of 1280 by 800: by a finger the
# submenus are child rings, round the home pie's own middle. "desktop" instead
# of "handheld" runs the same with the desktop's rows: each submenu is a pie of
# its own, by finger and by the pointer. KWin's fake pointer reaches Qt as a
# touchpad, which has rings on a handheld too; a mouse's node chain there is
# tick-tock-input's renderer test. With an input module from before the
# handheld's rows were on by default it skips (exit 77): it does not tell a pie
# that names no input what touches it.
#
# Usage: test-handheld.sh <handheld|desktop> <tick-tock-home> <qml import path>
#          <matrix> <fake input> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
rows="$1"; shift
if [ "$rows" = handheld ] && ! grep -q 'On by default on a PC handheld' "$3"; then
    echo "skip: this tick-tock-input does not have the handheld's rows on by default"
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
h="$TT_HOME"; r="$h/result"
# One fake input device for the whole session (test-new-window.sh).
"$TT_FAKE" sleep 900000 &
input_holder=$!
trap 'kill $input_holder 2>/dev/null' EXIT
call() { dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home "org.ticktock.Home.$@" 2>/dev/null | sed 's/^ *//; s/ *$//'; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
waitprop() { # <property> <value>: up to 15 s
    for _ in $(seq 1 150); do
        [ "$(prop "$1")" = "$2" ] && return 0
        sleep 0.1
    done
    return 1
}
point() { # <slice label>, once it is there and has settled
    for _ in $(seq 1 60); do
        p=$(call SlicePoint "string:$1")
        [ -n "$p" ] && { sleep 0.3; call SlicePoint "string:$1"; return; }
        sleep 0.25
    done
}
# How far a slice of the submenu is from the home pie's middle (640, $2): in a
# ring every one is as far, in a pie of its own they are not.
far() { point "$1" | awk -v y="$2" '{ printf "%d", sqrt(($1 - 640) ^ 2 + ($2 - y) ^ 2) + 0.5 }'; }
shape() {
    echo "$(far Lock "$1") $(far Sleep "$1") $(far Restart "$1")" \
        | awk '{ d = $1 > $2 ? $1 - $2 : $2 - $1; e = $1 > $3 ? $1 - $3 : $3 - $1; print ((d <= 12 && e <= 12 && $1 > 150) ? "ring" : "chain"), $0 }'
}
tap() { [ -n "$1" ] && "$TT_FAKE" sleep 100 touch-down 0 $1 touch-frame sleep 60 touch-up 0 touch-frame sleep 200; }
click() { [ -n "$1" ] && { set -- $1; "$TT_FAKE" move $(($1 + 6)) "$2" sleep 60 move $(($1 + 3)) "$2" sleep 60 move "$1" "$2" sleep 100 click left sleep 200; }; }
LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 \
    "$TT_APP" >"$h/app.log" 2>&1 &
pid=$!
for _ in $(seq 1 120); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.ticktock.Home 2>/dev/null \
        | grep -q true && break
    sleep 0.25
done
sleep 1
# The same input opens the submenu and chooses in it, so that no other one is
# used in between: the home pie by finger, twice (the second time the finger is
# the input in use already), by the pointer, and by the finger again. Then the
# fan from another component's widget, which does not say which input was
# pressed there: the finger that goes on with it has its rings.
for what in finger1 finger2 pointer1 pointer2 finger3 anchored1 anchored2; do
    case $what in
    anchored*) y=790; call SummonAnchored int32:640 int32:790 string:top string: >/dev/null ;;
    *) y=400; call SummonAt int32:640 int32:400 >/dev/null ;;
    esac
    waitprop IsOpen "boolean true"
    sleep 0.6
    case $what in
    pointer*) use=click ;;
    *) use=tap ;;
    esac
    $use "$(point 'Power actions')"
    waitprop Depth "int32 2"
    echo "$what=$(shape $y)" >>"$r"
    $use "$(point Lock)"
    waitprop IsOpen "boolean false"
    echo "$what-chose=$(prop LastAction)" >>"$r"
    sleep 0.5
done
kill "$pid"
echo "ended=1" >>"$r"
SESSION
chmod +x "$home/session.sh"

[ "$rows" = handheld ] && handheld=1 || handheld=0
TT_HOME="$home" TT_APP="$1" TT_QMLPATH="$2" TT_MATRIX="$3" TT_FAKE="$4" TT_NOCORE="$5" \
TICKTOCK_HANDHELD=$handheld TICKTOCK_INPUT_DEVICE=auto \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 QT_FORCE_STDERR_LOGGING=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 200 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
[ "$rows" = handheld ] && byfinger=ring || byfinger=chain
failed=0
check() { grep -q "^$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'ended=1' "the session did not come to its end"
for n in 1 2 3; do check "finger$n=$byfinger " "a finger's submenu is no $byfinger (time $n)"; done
for n in 1 2; do check "pointer$n=$byfinger " "the pointer's submenu is no $byfinger (time $n)"; done
for n in 1 2; do check "anchored$n=$byfinger " "a finger's submenu in the anchored fan is no $byfinger (time $n)"; done
for w in finger1 finger2 pointer1 pointer2 finger3 anchored1 anchored2; do check "$w-chose=.*[Ll]ock" "Lock was not chosen ($w)"; done
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home/app.log"; exit 1; }
