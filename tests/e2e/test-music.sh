#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The home pie's Music slice (musicSlice() in src/core/homemenu.h) end to end
# in a headless nested KWin, through real keys and clicks:
#   no player open: it starts the default music app; the pie closes once that
#   has started, and stays and says so when it can't;
#   a player opens or goes while the pie is open: the slice changes in place,
#   and the pie keeps its place and its aim;
#   with a player: the music control, with Space, Tab, Enter and Ctrl+Enter;
#   the last player goes while it is open: back to the pie.
# Skipped (77) where tick-tock-controls' desktop module is not at hand.
#
# Usage: test-music.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <test window> <fake windows service>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
export LANG=C.UTF-8 LC_ALL=C.UTF-8 XDG_MENU_PREFIX=plasma-
APP="$1"; QMLPATH="$2"; MATRIX="$3"; FAKE="$4"; TESTWIN="$5"; PLAYER="$6"
found=0
for d in $(echo "$QMLPATH" | tr ':' ' ') /usr/lib/qt6/qml /usr/lib/*/qt6/qml; do
    [ -d "$d/org/ticktock/controls/desktop" ] && grep -qs MediaPlayerSource "$d/org/ticktock/controls/desktop/"*.qmltypes && found=1
done
[ "$found" = 1 ] || { echo "skipped: no org.ticktock.controls.desktop with a MediaPlayerSource"; exit 77; }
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
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data/applications"
chmod 700 "$home/runtime"

app() { # <Exec>
    printf '[Desktop Entry]\nType=Application\nName=Tunewright\nExec=%s\nCategories=AudioVideo;\nMimeType=audio/mpeg;\nStartupNotify=false\n' "$1" \
        >"$home/data/applications/org.ticktock.Tunewright.desktop"
}
app "$TESTWIN \"Tune desk\" $home/windows.log org.ticktock.Tunewright"
printf '[Default Applications]\naudio/mpeg=org.ticktock.Tunewright.desktop\n' >"$home/config/mimeapps.list"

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
call() {
    m="$1"; shift
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home "org.ticktock.Home.$m" "$@" 2>/dev/null | sed 's/^ *//; s/ *$//'
}
until_is() { for _ in $(seq 1 40); do [ "$(prop "$1")" = "$2" ] && return 0; sleep 0.25; done; return 1; }
summon() { call SummonAt int32:640 int32:400 >/dev/null; until_is IsOpen "boolean true"; sleep 0.8; }
click_slice() { p=$(call SlicePoint "string:$1"); "$TT_FAKE" move $p sleep 200 click left sleep 900; }
open_player() { "$TT_PLAYER" --player "$h/player.log" >/dev/null 2>&1 & player=$!; pids="$pids $player"; until_is Music player; }
calls() { tr '\n' '|' <"$h/player.log" 2>/dev/null; }
# Running from login in a real session; started by the first search instead, it
# makes KWin 6.6 take the keyboard from the pie (as in test-home-search.sh).
dbus-send --session --print-reply --dest=org.kde.ActivityManager /ActivityManager/Activities \
    org.kde.ActivityManager.Activities.CurrentActivity >/dev/null 2>&1
kbuildsycoca6 >/dev/null 2>&1
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 "$TT_APP" >"$h/app.log" 2>&1 &
pids="$pids $!"
for _ in $(seq 1 120); do grep -q 'warmed up in\|no warm-up:' "$h/app.log" && break; sleep 0.25; done
# 1. No player: the default music app, from the mouse.
echo "app=$(prop Music)" >>"$r"
summon
click_slice Music
until_is IsOpen "boolean false"
echo "started=$(prop LastAction),$(prop IsOpen),$(prop LastClose),$(grep -c '^Tune desk started' "$h/windows.log")" >>"$r"
# 2. It can't start: the pie stays, and the hub says so; Esc closes it.
sed -i 's|^Exec=.*|Exec=/nowhere/tunewright|' "$XDG_DATA_HOME/applications/org.ticktock.Tunewright.desktop"
kbuildsycoca6 >/dev/null 2>&1
sleep 2
summon
click_slice Music
sleep 0.5
echo "refused=$(prop IsOpen),$(prop AimedLabel),$(prop HubDescription)" >>"$r"
"$TT_FAKE" key 1 sleep 900
echo "refused_esc=$(prop IsOpen)" >>"$r"
# 3. A player opens under the open pie: the slice changes, nothing else does.
summon
"$TT_FAKE" key 106 sleep 400
before="$(prop PieShape),$(prop AimedLabel),$(prop Zoom),$(call SliceLabels | tr '\n' '|')"
open_player
sleep 0.5
after="$(prop PieShape),$(prop AimedLabel),$(prop Zoom),$(call SliceLabels | tr '\n' '|')"
echo "live=$([ "$before" = "$after" ] && echo same || echo "$before / $after"),$(prop Music),$(prop IsOpen)" >>"$r"
# 4. The music control, from its slice; Space, then Tab and Enter (the bead
# is the first stop with one player), as Ctrl+Enter: the player comes forward
# and the pie closes.
click_slice Music
echo "control=$(prop Control),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 57 sleep 500
echo "space=$(calls)" >>"$r"
"$TT_FAKE" key 106 sleep 500
echo "right=$(calls)" >>"$r"
"$TT_FAKE" key 15 sleep 300 key 28 sleep 900
echo "tab_enter=$(calls),$(prop IsOpen)" >>"$r"
summon
click_slice Music
"$TT_FAKE" keydown 29 sleep 100 key 28 sleep 100 keyup 29 sleep 900
echo "ctrl_enter=$(calls),$(prop IsOpen)" >>"$r"
# 5. Esc goes back to the pie; found by the search; the Timepiece's fan has a
# plain action instead.
summon
click_slice Music
"$TT_FAKE" key 1 sleep 900
echo "esc=$(prop Control),$(prop IsOpen),$(prop Depth)" >>"$r"
"$TT_FAKE" key 1 sleep 900
summon
"$TT_FAKE" type music sleep 1500
# KRunner's runners answer one by one: until the list has been still for a while.
still=0
for _ in $(seq 1 60); do
    prop Results >"$h/results-now.txt"
    cmp -s "$h/results-now.txt" "$h/results.txt" && still=$((still + 1)) || still=0
    cp "$h/results-now.txt" "$h/results.txt"
    [ "$(prop Query)" = music ] && [ "$still" -ge 6 ] && break
    sleep 0.25
done
echo "search=$(grep -c '^Home pie.Music' "$h/results.txt")" >>"$r"
# Its row, from the selected one (KRunner's own matches may come first).
row=$(grep -n '^Home pie.Music' "$h/results.txt" | head -n 1 | cut -d: -f1)
for _ in $(seq 1 12); do
    [ "$(prop SelectedResult | awk '{print $NF}')" = "$((row - 1))" ] && break
    "$TT_FAKE" key 108 sleep 200
done
"$TT_FAKE" key 28 sleep 1200
echo "search_enter=$(prop SearchActive),$(prop Control)" >>"$r"
echo "others=$(call Menu | tr -d '\n' | grep -o '"type": *"music[a-z.]*"' | tr -d ' ')" >>"$r"
# A host that shows the control itself gets it, and is told of changes.
echo "host=$(call HostMenu | tr -d '\n' | grep -o '"type": *"music[a-z.]*"' | tr -d ' ')" >>"$r"
dbus-monitor --session "type='signal',interface='org.ticktock.Home',member='MenuItemChanged'" >"$h/changed.txt" 2>/dev/null &
pids="$pids $!"
sleep 0.5
# 6. The last player goes while the control is open: the pie, and the app's
# slice again.
kill $player
until_is Control ""
sleep 0.3
echo "gone=$(prop Control),$(prop IsOpen),$(prop Music)" >>"$r"
"$TT_FAKE" key 1 sleep 900
echo "end=$(prop IsOpen)" >>"$r"
echo "told=$(grep -c 'music.open' "$h/changed.txt")" >>"$r"
# The app still can't start: that host gets the words for its hub.
echo "staying=$(call ActivateStaying string:music)" >>"$r"
echo "staying_table=$(call ActivateStaying string:table),$(prop LastAction)" >>"$r"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_FAKE="$FAKE" TT_PLAYER="$PLAYER" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 170 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'app=app Tunewright' "with no player open, Music is not the default music app"
check 'started=music.open,boolean false,chosen,1' "Music did not start the default music app and close the pie"
check 'refused=boolean true,Music,Tunewright did not start' "an app that can't start did not leave the pie open with the hub saying so"
check 'refused_esc=boolean false' "Esc did not close the pie after that"
check 'live=same,player,boolean true' "a player opening under the open pie moved it, its aim or its slices"
check 'control=music,boolean true' "Music did not open the music control"
check 'space=Pause|' "Space did not play or pause"
check 'right=Pause|Next|' "Right did not skip to the next song"
check 'tab_enter=Pause|Next|Raise|,boolean false' "Tab and Enter did not open the player and close the pie"
check 'ctrl_enter=Pause|Next|Raise|Raise|,boolean false' "Ctrl+Enter did not open the player and close the pie"
check 'esc=,boolean true,int32 1' "Esc did not go back from the music control to the pie"
check 'search=1' "the search did not find Music"
check 'search_enter=boolean false,music' "Enter on it did not open the music control"
check 'others="type":"music.player"' "Menu() did not give other hosts a plain action"
check 'gone=,boolean true,app Tunewright' "the last player going did not lead back to the pie"
check 'host="type":"music"' "HostMenu() did not give the music control"
check 'told=1' "a host was not told that Music changed"
check 'staying=Tunewright did not start' "ActivateStaying did not say why the app did not start"
check 'staying_table=,home.table' "ActivateStaying did not run a plain action"
check 'end=boolean false' "Esc did not close the pie at the end"
grep 'tick-tock-home: .*[Mm]usic' "$home/app.log" 2>/dev/null | sed 's/^/app: /'
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home/app.log" 2>/dev/null; exit 1; }
