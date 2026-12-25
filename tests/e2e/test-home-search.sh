#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Milestone M3's exit check for the home pie and search, end to end in a
# headless nested KWin (kwin_wayland --virtual), with no KWin plugin:
#   typing in the home pie swaps it for the overlay with grouped KRunner
#   results, and Enter launches the best match; every home slice that exists
#   works from the mouse, keyboard, touchpad and touch screen rows (the pen
#   row needs a tablet, which KWin's fake input has not). Also: SummonAnchored,
#   the home pie opened from another component's widget as an anchored fan,
#   and Menu and Activate for a component that draws the fan itself; the
#   Windows slice opening the window overview (org.ticktock.Windows).
#
# Two test apps are installed as desktop files: Tidewatch, whose window "Tide
# tables" is open, and Harbormaster, not running. Meta is tapped through
# KWin's fake-input protocol; KWin runs the home's KWin script (installed in
# the nested session's own data folder), which calls tick-tock-home with the
# pointer position. Power actions and settings pages run dry
# (TICKTOCK_HOME_DRY_RUN=1).
#
# Step 14 crashes tick-tock-home on purpose. That run, and KCrash's restarts of
# it, leave no core and start no DrKonqi: under `ulimit -c 0`, with KDE_DEBUG=1
# (KCrash starts no DrKonqi itself) and with ticktock-home-no-core preloaded
# (tests/e2e/no-core.c), which makes the process undumpable before main. With
# systemd-coredump in core_pattern the kernel ignores RLIMIT_CORE; each entry
# it writes starts DrKonqi's "crashed" notification in the real session.
#
# Usage: test-home-search.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <test window> <kwin script folder> <krunner probe>
#          <fake windows service> <no-core library>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there; TICKTOCK_WAYLAND_DEBUG=1 logs
# the app's Wayland traffic; TICKTOCK_GDB=1 runs the app under gdb.
set -u
# One UTF-8 locale for KService's cache (its file name carries the locale)
# and every program in the session.
export LANG=C.UTF-8 LC_ALL=C.UTF-8
# KService lists apps through the XDG menu; a Plasma session selects Plasma's
# (startplasma sets this).
export XDG_MENU_PREFIX=plasma-
APP="$1"; QMLPATH="$2"; MATRIX="$3"; FAKE="$4"; TESTWIN="$5"; KWINSCRIPT="$6"; PROBE="$7"; FAKEWINDOWS="$8"; NOCORE="$9"

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d)
fi
# The nested session runs in a process group of its own, killed whole at the
# end: whatever outlives its bus (a timeout, a helper, a restarted app) goes
# with it.
group="$home/session.pgid"
# On failure the logs stay for diagnosis (CI uploads them): copied into the
# test's build folder (ctest's working directory), failed-logs/<test>/.
finish() {
    kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null
    if [ "${failed:-0}" = 1 ] && [ -z "${TICKTOCK_TEST_KEEP:-}" ]; then
        kept="$PWD/failed-logs/$(basename "$0" .sh)"
        rm -rf "$kept"; mkdir -p "$kept"
        for f in "$home"/*.log "$home"/*.txt "$home/result" "$home/session.sh"; do [ -f "$f" ] && cp "$f" "$kept/"; done
        echo "logs kept in $kept"
    fi
    [ -n "${TICKTOCK_TEST_KEEP:-}" ] || rm -rf "$home"
}
trap finish EXIT
trap 'exit 143' INT TERM # the EXIT trap then runs too
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data/kwin/scripts" "$home/data/applications"
# The touch screen's hold, 1 s instead of 0.5 s (SH-C3): on a loaded CI runner
# the app handled an 80 ms tap's lift after its hold timer had fired, so the
# tap went back a level and closed the pie with nothing chosen. The hold
# steps hold for 2 s. (The input layer judging a hold by the events' own
# times is tick-tock-input's fix.)
if sed 's/"hold": { "ms": 500,/"hold": { "ms": 1000,/' "$MATRIX" >"$home/matrix.json" && grep -q '"ms": 1000' "$home/matrix.json"; then
    MATRIX="$home/matrix.json"
else
    echo "note: the matrix's touch hold was not found; the test runs with its own" >&2
fi
chmod 700 "$home/runtime"
cp -r "$KWINSCRIPT" "$home/data/kwin/scripts/tick-tock-home"
# The home's KWin script is enabled only once Plasma's launcher holds Meta
# (below), as at a real login, where plasmashell registers it first.
cat >"$home/config/kwinrc" <<CONF
[Plugins]
tick-tock-homeEnabled=false
CONF
# As in a Plasma account (the Dell lab's, 2026-11-30): Plasma's launcher holds
# Meta, so the home's KWin script does not get it when KWin starts, and KWin's
# "Edit Tiles" keeps its default Meta+T (the Table slice's quick-select, plate
# p. 58). tick-tock-home must take both and give them back on exit
# (src/host/homeapp/shortcutowner.h).
printf '[plasmashell]\nactivate application launcher=Meta\\tAlt+F1,Meta\\tAlt+F1,Activate Application Launcher\n' >"$home/config/kglobalshortcutsrc"
# Favorites in the old file, as an existing person has them: the first run
# moves it into ticktockrc [Home] (src/host/homeapp/settingsmigration.h), and
# the steps below find them in the pie (Favorites' first app is Harbormaster).
cat >"$home/config/tick-tock-homerc" <<CONF
[Favorites]
Apps=org.ticktock.Harbormaster,org.ticktock.Tidewatch
CONF
# StartupNotify=false: KWin 6.8.3 crashes in a headless session when a window
# of an app with startup notification asks for an activation token
# (docs/status.md).
for app in "Tidewatch|Tide tables|Tide table viewer|Utility;" "Harbormaster|Harbor charts|Chart viewer|Network;"; do
    id=${app%%|*}; rest=${app#*|}; title=${rest%%|*}; rest=${rest#*|}; generic=${rest%%|*}; cats=${rest#*|}
    cat >"$home/data/applications/org.ticktock.$id.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=$id
GenericName=$generic
Exec=$TESTWIN "$title" $home/windows.log org.ticktock.$id
Icon=applications-other
Categories=$cats
StartupNotify=false
DESKTOP
done
# Nine games, so Apps > Games (and All apps) hold more than eight and open as
# the A to Z reel (step 8c). They never run here.
for game in Ironwood Hazel Gum Fir Elm Dogwood Cedar Birch Ash; do
    printf '[Desktop Entry]\nType=Application\nName=%s\nExec=true\nCategories=Game;\nStartupNotify=false\n' "$game" \
        >"$home/data/applications/org.ticktock.game.$game.desktop"
done
# The default music app, so Music is the same whatever this machine has
# installed (test-music.sh has the slice's other states).
printf '[Desktop Entry]\nType=Application\nName=Tunewright\nExec=true\nCategories=AudioVideo;\nMimeType=audio/mpeg;\nStartupNotify=false\n' \
    >"$home/data/applications/org.ticktock.Tunewright.desktop"
printf '[Default Applications]\naudio/mpeg=org.ticktock.Tunewright.desktop\n' >"$home/config/mimeapps.list"
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" kbuildsycoca6 >/dev/null 2>&1

# The nested session's script: static text that reads its settings from the
# environment KWin passes down.
cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
# What this script starts, by pid: `kill $(jobs -p)` kills nothing in dash
# (the Dell's and Debian's /bin/sh), where $(...) runs without the jobs.
# The restarted tick-tock-home (KCrash) is killed by the outer script's
# process group.
pids=""
trap 'kill $pids 2>/dev/null' EXIT
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 900000 &
pids="$pids $!"
export QT_QPA_PLATFORM=wayland
# A KDE desktop, as the Tick-Tock session is: kde-mimeapps.list then names the
# defaults (HS-16: without it Files resolved to Kate).
export XDG_CURRENT_DESKTOP=KDE
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"
# Where the time goes: when each numbered step starts (the outer script
# prints the slowest).
step() { echo "$(date +%s.%N) $1" >>"$h/steps.txt"; }
step start
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
call() {
    m="$1"; shift
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home "org.ticktock.Home.$m" "$@" 2>/dev/null | sed 's/^ *//; s/ *$//'
}
# A slice's point, once it exists: a ring that has only just opened has none
# yet, and a loaded machine takes longer than any fixed sleep.
slice_point() {
    for _ in $(seq 1 40); do
        p=$(call SlicePoint "string:$1")
        [ -n "$p" ] && { sleep 0.3; echo "$p"; return; }
        sleep 0.25
    done
}
# Every gesture waits, after its own sleeps, until the pie's and the search's
# state has stopped changing, so the reads that follow see the settled state
# on a loaded machine too (not a fixed time).
cat >"$h/fake-settled" <<'WRAP'
#!/bin/sh
"$TT_FAKE_REAL" "$@"; rc=$?
snap() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.GetAll \
        string:org.ticktock.Home 2>/dev/null | tr -d ' \n' | sed 's/Zoom[^A-Z]*//g'
}
prev=$(snap); same=0
for _ in $(seq 1 50); do
    sleep 0.15; cur=$(snap)
    if [ "$cur" = "$prev" ]; then same=$((same + 1)); [ "$same" -ge 2 ] && break; else same=0; prev="$cur"; fi
done
exit $rc
WRAP
chmod +x "$h/fake-settled"
export TT_FAKE_REAL="$TT_FAKE"
TT_FAKE="$h/fake-settled"
# One fake-input connection per gesture: each connection adds a fake pointer
# device in KWin (tick-tock-input's tests/e2e).
# Meta at a point, then until the pie is open (a loaded machine can take longer
# than the fixed sleep; if it still is not open after 6 s, Meta once more).
# A third argument shortens the fixed wait after Meta (ms, default 900) where
# what follows polls for what it needs (a slice's point, the aim); the polling
# grows by as much, so Meta is retried no sooner.
wait_open() { for _ in $(seq 1 ${1:-24}); do [ "$(prop IsOpen)" = "boolean true" ] && return 0; sleep 0.25; done; return 1; }
meta_at() {
    "$TT_FAKE" move "$1" "$2" sleep 300 key 125 sleep "${3:-900}"
    wait_open $((24 + (900 - ${3:-900}) / 250)) || { META_RETRIES=$((META_RETRIES + 1)); echo "retried Meta: the pie was not open 6 s after Meta at $1,$2 (retry $META_RETRIES)" >&2; "$TT_FAKE" key 125 sleep 900; wait_open; }
}
META_RETRIES=0
# Points along a direction (degrees clockwise from 12 o'clock) from (x, y).
along() {
    awk -v a="$1" -v x="$2" -v y="$3" -v d="$4" 'BEGIN { r = a * 3.14159265 / 180; printf "%d %d", x + d * sin(r), y - d * cos(r) }'
}

# The activity manager runs from login in a real session. Started here by
# the first search instead, its new current activity makes KWin 6.6 activate
# a window and take the keyboard from the pie (docs/status.md).
dbus-send --session --print-reply --dest=org.kde.ActivityManager /ActivityManager/Activities \
    org.kde.ActivityManager.Activities.CurrentActivity >/dev/null 2>&1
# KService's cache, built again in the session's own environment, so the test
# apps are in it for KRunner and the home pie alike.
mkdir -p "$XDG_DATA_HOME/tick-tock/pies" && cp "$TT_DESCRIPTOR" "$XDG_DATA_HOME/tick-tock/pies/home.json"
kbuildsycoca6 --noincremental >/dev/null 2>&1
"$TT_TESTWIN" "Tide tables" "$h/windows.log" org.ticktock.Tidewatch >"$h/tide.log" 2>&1 &
pids="$pids $!"
sleep 1
"$TT_TESTWIN" "Other" "$h/windows.log" >"$h/other.log" 2>&1 &
pids="$pids $!"
sleep 1.5
# As at the Dell lab's login: plasmashell's "Activate Application Launcher"
# is registered and holds Meta (and Alt+F1), and KWin's "Edit Tiles" holds
# Meta+T (a headless KWin loads no tiles editor, so it stands in here), before
# the home's KWin script asks for Meta. Key codes are kglobalaccel's: Meta
# 16777250, Alt+F1 150994992, Meta+T 268435540.
ga() { dbus-send --session --print-reply --dest=org.kde.kglobalaccel /kglobalaccel "org.kde.KGlobalAccel.$@" >/dev/null 2>&1; }
launcher='array:string:plasmashell,activate application launcher,plasmashell,Activate Application Launcher'
tiles='array:string:kwin,Edit Tiles,KWin,Toggle Tiles Editor'
ga doRegister "$launcher"
ga setShortcut "$launcher" array:int32:16777250,150994992 uint32:8
ga setShortcut "$launcher" array:int32:16777250,150994992 uint32:6
ga doRegister "$tiles"
ga setShortcut "$tiles" array:int32:268435540 uint32:8
ga setShortcut "$tiles" array:int32:268435540 uint32:6
sed -i 's/tick-tock-homeEnabled=false/tick-tock-homeEnabled=true/' "$XDG_CONFIG_HOME/kwinrc"
dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure >/dev/null 2>&1
sleep 1.5
echo "s_before=$("$TT_APP" --describe-shortcuts 2>/dev/null | tr '\n' '|')" >>"$r"
# That first run moved the old tick-tock-homerc into ticktockrc [Home], once.
echo "o_moved=$([ -e "$XDG_CONFIG_HOME/tick-tock-homerc" ] && echo old-left),$([ -e "$XDG_CONFIG_HOME/tick-tock-homerc.migrated" ] && echo renamed),$(sed -n '/^\[Home\]$/,/^\[/p' "$XDG_CONFIG_HOME/ticktockrc" 2>/dev/null | grep '^FavoriteApps=')" >>"$r"
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 \
    QT_LOGGING_RULES="org.ticktock.input.debug=true;org.ticktock.homesearch.debug=true" WAYLAND_DEBUG="${TT_WAYLAND_DEBUG:-0}" ${TT_GDB:+gdb -q -batch -ex "set pagination off" -ex "set breakpoint pending on" -ex "break QSocketNotifier::setEnabled if \$_thread != 1" -ex run -ex "thread apply all bt 25" --args} "$TT_APP" >"$h/app.log" 2>&1 &
app_pid=$!
pids="$pids $app_pid"
for i in $(seq 1 50); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.Home 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done

step 0
# 0. Who holds Meta and Meta+T: before tick-tock-home started (its
# --describe-shortcuts asks kglobalaccel) and after it took them.
sleep 0.5
echo "s_after=$(prop Shortcuts | tr '\n' '|')|" >>"$r"

# The warm-up at start (HS-13) is over before the first Meta, as after a login;
# one in the middle of it is tests/e2e/test-warmup.sh's. Slow runners take
# a second or more for it.
for _ in $(seq 1 60); do grep -q 'warmed up in\|no warm-up:' "$h/app.log" && break; sleep 0.25; done
echo "a_warm=$(grep -o 'warmed up in [0-9]* ms ([a-z :]*)\|no warm-up' "$h/app.log" | head -n 1)" >>"$r"

step 1
# 1. Meta opens the home pie at the pointer, with its eight slices.
meta_at 500 400
# The first Meta opens the pie by itself, with no retry (a retry would hide a
# real failure on a slow machine).
echo "a_retry=$META_RETRIES" >>"$r"
echo "a_summon=$(prop LastSummon)" >>"$r"
# Apps comes from KDE's menu, as Plasma's launcher (src/host/homeapp/kdemenu.h).
echo "a_apps=$(grep -o "Apps: [0-9]* apps from [A-Za-z']*" "$h/app.log" | tail -1)" >>"$r"
# Where the first pie after start is drawn, not only where it was asked for:
# a whole pie centred on the pointer (on the Dell, the first one opened in the
# top-right corner).
echo "a_shape=$(prop PieShape)" >>"$r"
echo "a_open=$(prop IsOpen)" >>"$r"
call SliceLabels | tr '\n' '|' | sed 's/^/a_slices=/; s/$/\n/' >>"$r"
# Apps > Files opens the session's file manager: Dolphin where it is installed.
# The app is read from the Files item's own object, whatever its key order:
# the menu format writes "action" before "id", so the text after "id":"files"
# is the next item's (on the Dell, Internet's Falkon).
files=$(call Menu | tr -d '\n' | awk '{ s = s $0 } END {
    n = length(s); d = 0; q = 0
    for (i = 1; i <= n; i++) {
        c = substr(s, i, 1)
        if (q) { if (c == "\\") i++; else if (c == "\"") q = 0; continue }
        if (c == "\"") q = 1
        else if (c == "{") at[++d] = i
        else if (c == "}") {
            o = substr(s, at[d], i - at[d] + 1); d--
            if (o ~ /"id": *"files"/) {
                if (match(o, /"app": *"[^"]*"/)) { a = substr(o, RSTART, RLENGTH); sub(/^"app": *"/, "", a); sub(/"$/, "", a); print a }
                exit
            }
        }
    } }')
if [ -e /usr/share/applications/org.kde.dolphin.desktop ]; then echo "a_files=$files" >>"$r"; else echo "a_files=no-dolphin" >>"$r"; fi

step 2
# 2. Typing swaps the pie for the overlay; KRunner's results, grouped; Enter
# launches the best match.
"$TT_FAKE" type harb sleep 2000
echo "b_search=$(prop SearchActive)" >>"$r"
echo "b_query=$(prop Query)" >>"$r"
# KRunner's runners answer one by one: wait for the ranking to settle.
for i in $(seq 1 24); do [ "$(prop BestMatch)" = "Harbormaster" ] && break; sleep 0.25; done
echo "b_best=$(prop BestMatch)" >>"$r"
dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
    string:org.ticktock.Home string:Results 2>/dev/null | sed 's/^ *variant *//; s/^ *//' >"$h/results-harb.txt"
# The same results as KRunner's own model (README, "Done when").
# The probe is a second KRunner in a process of its own; it sometimes comes
# back empty (seen once in eight runs on Arch), so an empty answer is asked
# again, up to three times. A wrong answer is never retried.
for try in 1 2 3; do
    QT_FORCE_STDERR_LOGGING=1 "$TT_PROBE" harb >"$h/probe-$try.txt" 2>>"$h/probe-err.log"; echo "exit $?" >>"$h/probe-$try.txt"
    awk -F '\t' '$1 == "0" { print $7 }' "$h/probe-$try.txt" | sort -u >"$h/krunner-harb.txt"
    [ -s "$h/krunner-harb.txt" ] && break
    echo "probe for \"harb\" came back empty (try $try)" >>"$h/probe-retries.log"
    sleep 1
done
awk -F '\t' '$1 != "Home pie" && $2 !~ /^Search the web for/ && NF >= 2 { print $2 }' "$h/results-harb.txt" | sort -u >"$h/overlay-harb.txt"
if [ -s "$h/krunner-harb.txt" ] && cmp -s "$h/krunner-harb.txt" "$h/overlay-harb.txt"; then echo "b_same_as_krunner=yes" >>"$r"; else echo "b_same_as_krunner=no" >>"$r"; fi
"$TT_FAKE" key 28 sleep 2000
echo "b_open_after_enter=$(prop IsOpen)" >>"$r"
echo "b_action=$(prop LastAction)" >>"$r"
echo "b_started=$(grep -c '^Harbor charts started' "$h/windows.log")" >>"$r"

step 3
# 3. An open window ranks above its app: "tidewatch" names the app, and Enter
# switches to its open window.
meta_at 600 400
"$TT_FAKE" type tidewatch sleep 2000
# On the Dell, KRunner can still be answering an earlier, shorter query after
# 2 s: wait for it, up to 10 s more (a wrong ranking still fails below).
for i in $(seq 1 40); do [ "$(prop BestMatch)" = "Tide tables" ] && break; sleep 0.25; done
sleep 0.5
echo "c_best=$(prop BestMatch)" >>"$r"
dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
    string:org.ticktock.Home string:Results 2>/dev/null | sed 's/^ *variant *//; s/^ *//' >"$h/results-tidewatch.txt"
echo "c_first=$(head -n 1 "$h/results-tidewatch.txt" | cut -f1,2 | tr '\t' '|')" >>"$r"
"$TT_FAKE" key 28 sleep 1500
echo "c_action=$(prop LastAction)" >>"$r"
echo "c_tide_last=$(grep '^Tide tables ' "$h/windows.log" | tail -n 1)" >>"$r"
echo "c_tide_started=$(grep -c '^Tide tables started' "$h/windows.log")" >>"$r"

step 4
# 4. Backspace on an empty field and Esc bring back the pie with the same aim;
# a second Esc closes it (rule 2.49). The arrow keys aim first.
meta_at 500 400
"$TT_FAKE" key 106 sleep 300 key 106 sleep 400
aim=$(prop AimedLabel)
echo "d_aim=$aim" >>"$r"
"$TT_FAKE" type t sleep 600
echo "d_search=$(prop SearchActive)" >>"$r"
"$TT_FAKE" key 14 sleep 400
echo "d_after_one=$(prop SearchActive),$(prop Query)" >>"$r"
"$TT_FAKE" key 14 sleep 600
echo "d_restored=$(prop SearchActive),$(prop IsOpen),$(prop AimedLabel)" >>"$r"
"$TT_FAKE" type s sleep 600 key 1 sleep 600
# On the Dell, KRunner's answer for "s" can keep the app busy past 600 ms, so
# Esc lands later: wait for the field to close, up to 3 s more.
for i in $(seq 1 12); do [ "$(prop SearchActive)" = "boolean false" ] && break; sleep 0.25; done
echo "d_esc=$(prop SearchActive),$(prop IsOpen),$(prop AimedLabel)" >>"$r"
"$TT_FAKE" key 1 sleep 600
echo "d_second_esc=$(prop IsOpen)" >>"$r"

step 4b
# 4b. Meta tapped while the home pie is open closes it, and so it does over
# the search (the maintainer's decision of 2026-12-07, HS-18). While a pie is
# open global shortcuts are blocked, so this Meta reaches the pie's window.
meta_at 500 400
"$TT_FAKE" key 125 sleep 800
echo "d_meta_closes=$(prop IsOpen),$(prop WindowVisible),$(prop PieInput | cut -d' ' -f2)" >>"$r"
meta_at 500 400
"$TT_FAKE" type tide sleep 800
"$TT_FAKE" key 125 sleep 800
echo "d_meta_closes_search=$(prop IsOpen),$(prop SearchActive)" >>"$r"
for i in 1 2; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done

step 5
# 5. Mouse: a loose flick toward Table, far past the drawn pie (rule 1.12),
# and a click.
meta_at 500 400
angle=$(call SliceDirection string:Table | awk '{print $NF}')
path=""
for d in 60 120 200 320; do path="$path move $(along "$angle" 500 400 "$d") sleep 40"; done
"$TT_FAKE" sleep 200 $path click left sleep 900
echo "e_table_direction=$angle" >>"$r"
echo "e_action=$(prop LastAction)" >>"$r"
echo "e_open=$(prop IsOpen)" >>"$r"

step 5b
# 5b. The first Meta after start is not much slower than the next ones
# (HS-13): the app's own "N ms after Meta" lines, the first against the median
# of the next three, with 40 ms to spare for a loaded machine.
grep -o '[0-9]* ms after Meta' "$h/app.log" | head -n 4 | awk '{print $1}' | tr '\n' ' ' | {
    read -r first a b c
    median=$(printf '%s\n' "$a" "$b" "$c" | sort -n | sed -n 2p)
    echo "a_first_meta=$first,$median,$([ -n "$first" ] && [ -n "$median" ] && [ "$((first * 2))" -le "$((median * 3 + 80))" ] && echo ok || echo slow)" >>"$r"
}
# The same for what is seen, the first frame drawn, which those lines leave
# out: without the warm-up it came 2 to 3 times later than the next ones'.
grep -o 'first frame drawn at [0-9]* ms' "$h/app.log" | head -n 4 | awk '{print $5}' | tr '\n' ' ' | {
    read -r first a b c
    median=$(printf '%s\n' "$a" "$b" "$c" | sort -n | sed -n 2p)
    echo "a_first_frame=$first,$median,$([ -n "$first" ] && [ -n "$median" ] && [ "$((first * 2))" -le "$((median * 3 + 80))" ] && echo ok || echo slow)" >>"$r"
}

step 6
# 6. Keyboard: the arrow keys step around the ring (dimmed slices are
# skipped: Apps, Table, Power actions), Enter opens Power actions as a child
# ring, Right aims Lock, Enter chooses it.
meta_at 500 400
"$TT_FAKE" key 106 sleep 200 key 106 sleep 200 key 106 sleep 300
echo "f_aim=$(prop AimedLabel)" >>"$r"
"$TT_FAKE" key 28 sleep 500
echo "f_depth=$(prop Depth)" >>"$r"
"$TT_FAKE" key 106 sleep 300
echo "f_ring_aim=$(prop AimedLabel)" >>"$r"
"$TT_FAKE" key 28 sleep 600
echo "f_action=$(prop LastAction)" >>"$r"
echo "f_open=$(prop IsOpen)" >>"$r"

step 7
# 7. Quick-select: Meta+T chooses Table at once (rule 2.35; plate p. 58).
meta_at 500 400
"$TT_FAKE" keydown 125 sleep 100 key 20 sleep 100 keyup 125 sleep 800
echo "g_action=$(prop LastAction)" >>"$r"
echo "g_open=$(prop IsOpen)" >>"$r"

step 7b
# 7b. A quick-select typed into the overlay still selects the pie's slice: Meta+P
# opens Power actions, and the pie comes back with it.
meta_at 500 400
"$TT_FAKE" type x sleep 500
echo "g2_search=$(prop SearchActive)" >>"$r"
"$TT_FAKE" keydown 125 sleep 100 key 25 sleep 100 keyup 125 sleep 800
echo "g2_after=$(prop SearchActive),$(prop IsOpen),$(prop Depth)" >>"$r"
"$TT_FAKE" key 1 sleep 300 key 1 sleep 500

step 7b2
# 7b2. A ring of the home pie is found by the search (LW-57): "favo", then
# Enter brings back the pie open at Favorites.
meta_at 500 400
"$TT_FAKE" type favo sleep 800
for i in $(seq 1 24); do [ "$(prop BestMatch)" = "Favorites" ] && break; sleep 0.25; done
echo "g3_best=$(prop BestMatch)" >>"$r"
"$TT_FAKE" key 28 sleep 900
echo "g3_ring=$(prop SearchActive),$(prop IsOpen),$(prop Depth)" >>"$r"
for i in 1 2 3; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done

step 7c
# 7c. Answers (rule 2.47, plate p. 60): a number starts the search like a
# letter; a sum answers as the best match, and Enter copies it and closes.
meta_at 500 400
"$TT_FAKE" type 2+3 sleep 500
# Wait for the answer itself: the calculator runner can be slow on a loaded
# machine (first use), and Enter before it arrives has nothing to copy.
for i in $(seq 1 80); do [ -n "$(prop BestMatch)" ] && break; sleep 0.25; done
sleep 0.3
echo "i_best=$(prop BestMatch)" >>"$r"
"$TT_FAKE" key 28 sleep 800
for i in $(seq 1 20); do [ "$(prop IsOpen)" = "boolean false" ] && break; sleep 0.25; done
echo "i_after=$(prop IsOpen),$(prop LastAction)" >>"$r"
# Whatever happened, leave the pie closed so the next step starts clean.
for i in 1 2 3; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done

step 8
# 8. Touchpad (KWin's fake pointer reaches Qt as a touchpad): the pie
# navigation rule's held path at each level (tick-tock-pie-engine#39; moving
# alone never opens or chooses): pressed at the hub, out to Favorites,
# released (its ring opens there, at the release), then pressed again, up to
# its first app, released.
meta_at 500 400
fav=$(call SliceDirection string:Favorites | awk '{print $NF}')
stroke="down left"
for d in 40 90 150 220 290; do stroke="$stroke move $(along "$fav" 500 400 "$d") sleep 40"; done
tip=$(along "$fav" 500 400 290)
stroke="$stroke sleep 100 up left sleep 500 down left"
for d in 50 110 180 260; do stroke="$stroke move $(along 0 ${tip% *} ${tip#* } "$d") sleep 40"; done
"$TT_FAKE" sleep 200 $stroke up left sleep 1500
echo "h_favorites_direction=$fav" >>"$r"
echo "h_action=$(prop LastAction)" >>"$r"
echo "h_started=$(grep -c '^Harbor charts started' "$h/windows.log")" >>"$r"

step 8b
# 8b. Touch screen (the matrix's touch-screen row, through KWin's fake touch):
# a tap on Table chooses it; a tap on Power actions opens its ring, a hold
# goes back (rule 2.10; held at the root's hub, where the release that
# follows chooses nothing), and taps on Power actions and then Lock choose
# Lock.
# An empty point (a slice that never appeared) sends nothing: touch-down with
# no coordinates would misread the gesture's arguments.
tap() {
    [ -n "$1" ] || { echo "note: tap on a slice with no point" >&2; return; }
    "$TT_FAKE" sleep 150 touch-down 0 $1 touch-frame sleep 80 touch-up 0 touch-frame sleep 700
}
meta_at 500 400
tap "$(slice_point Table)"
echo "t_tap=$(prop LastAction),$(prop IsOpen)" >>"$r"
meta_at 500 400
tap "$(slice_point 'Power actions')"
echo "t_ring=$(prop Depth),$(prop IsOpen)" >>"$r"
# The engine is told the input in use (IN-1).
echo "t_input=$(prop PieInput)" >>"$r"
"$TT_FAKE" sleep 150 touch-down 0 500 400 touch-frame sleep 2000 touch-up 0 touch-frame sleep 700
echo "t_hold=$(prop Depth),$(prop IsOpen)" >>"$r"
tap "$(slice_point 'Power actions')"
tap "$(slice_point Lock)"
echo "t_lock=$(prop LastAction),$(prop IsOpen)" >>"$r"

step 8c
# 8c. A level of more than eight opens as the controls' A to Z reel in the
# pie's place (rules 2.15 and 2.21; tick-tock-controls): Apps > Games, nine
# games, by clicks; Enter picks the name at the marker, the first A to Z. All
# apps too; Esc (Back) closes the reel and brings back the Apps ring.
click_on() { "$TT_FAKE" move $1 sleep 200 click left sleep 800; }
meta_at 500 400
click_on "$(slice_point Apps)"
click_on "$(slice_point Games)"
echo "r_games=$(prop Control),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 28 sleep 900
echo "r_pick=$(prop LastAction),$(prop Control),$(prop IsOpen)" >>"$r"
# A letter typed over the reel spins it there instead of searching (LW-53):
# "e" then Enter picks Elm.
meta_at 500 400
click_on "$(slice_point Apps)"
click_on "$(slice_point Games)"
"$TT_FAKE" type e sleep 900
echo "r_letter=$(prop SearchActive),$(prop Control)" >>"$r"
"$TT_FAKE" key 28 sleep 900
echo "r_letter_pick=$(prop LastAction)" >>"$r"
for i in 1 2 3; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done
# A slide round the reel's letters keeps the pointer until it is let go (the
# maintainer, 2026-12-18): from A to E with a right-click, a typed letter,
# Shift+F10 and a wheel notch on the way, nothing closes, searches or opens;
# let go it has landed on Elm, which Enter picks.
meta_at 500 400
click_on "$(slice_point Apps)"
click_on "$(slice_point Games)"
la=$(call ReelLetter string:A); le=$(call ReelLetter string:E)
if [ "$la" = none ]; then
    echo "r_slide=none" >>"$r"
else
    asked=$(grep -c '^ShowAppActions' "$h/overview.log" 2>/dev/null)
    [ -n "$la" ] && [ -n "$le" ] && "$TT_FAKE" move $la sleep 300 down left sleep 50 move $le sleep 300 click right sleep 200 type c sleep 200 \
        keydown 42 sleep 100 key 68 sleep 100 keyup 42 sleep 200 wheel 15 sleep 300 up left sleep 900
    echo "r_slide=$(prop Control),$(prop SearchActive),$(($(grep -c '^ShowAppActions' "$h/overview.log" 2>/dev/null) - asked))" >>"$r"
    "$TT_FAKE" key 28 sleep 900
    echo "r_slide_pick=$(prop LastAction)" >>"$r"
fi
for i in 1 2 3; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done
# Scrolling turns the reel in the home pie opened by Meta: after scrolling
# down, Enter picks another game than the first.
meta_at 500 400
click_on "$(slice_point Apps)"
click_on "$(slice_point Games)"
"$TT_FAKE" move 500 400 sleep 200 wheel 15 sleep 200 wheel 15 sleep 200 wheel 15 sleep 900
"$TT_FAKE" key 28 sleep 900
echo "r_wheel=$(prop LastAction),$(prop IsOpen)" >>"$r"
meta_at 500 400
click_on "$(slice_point Apps)"
click_on "$(slice_point 'All apps')"
echo "r_all=$(prop Control)" >>"$r"
"$TT_FAKE" key 1 sleep 900
echo "r_back=$(prop Control),$(prop Depth),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 400 key 1 sleep 600

step 8d
# 8d. Opened as a fan, the home pie takes its fan order (home.json's
# layoutFan): left to right on the bottom edge, from Meta and from the clock.
left_to_right() {
    for s in Apps Windows Context Table 'Power actions' Settings Music Favorites; do
        echo "$(call SliceDirection "string:$s" | awk '{print int($NF + 90.5) % 360}') $s"
    done | sort -n | cut -d' ' -f2- | tr '\n' '|'
}
meta_at 640 799
echo "fan_meta=$(left_to_right)" >>"$r"
"$TT_FAKE" key 1 sleep 600
call SummonAnchored int32:640 int32:790 string:top string: >/dev/null
sleep 0.8
echo "fan_clock=$(left_to_right)" >>"$r"
"$TT_FAKE" key 1 sleep 600
step 9
# 9. Opened from another component's widget (The Timepiece's clock, rule
# 4.2): SummonAnchored over D-Bus opens the home pie as the engine's anchored,
# hubless fan, apex exactly at the point and opening toward the named side;
# a flick and a click toward Table choose it here, in tick-tock-home.
call SummonAnchored int32:640 int32:790 string:top string:
sleep 0.8
echo "j_shape=$(prop PieShape)" >>"$r"
echo "j_summon=$(prop LastSummon)" >>"$r"
call SliceLabels | tr '\n' '|' | sed 's/^/j_slices=/; s/$/\n/' >>"$r"
angle=$(call SliceDirection string:Table | awk '{print $NF}')
path="move 640 790 sleep 100"
for d in 60 120 200 320; do path="$path move $(along "$angle" 640 790 "$d") sleep 40"; done
"$TT_FAKE" sleep 200 $path click left sleep 900
echo "j_table_direction=$angle" >>"$r"
echo "j_action=$(prop LastAction)" >>"$r"
echo "j_open=$(prop IsOpen)" >>"$r"
# A quarter fan in a corner, on the screen named as the window reports it;
# the keyboard works in it as in step 6 (Right steps Power actions,
# Settings, Table in the fan order; Esc closes).
screen=$(prop PieShape | awk '{print $NF}')
call SummonAnchored int32:10 int32:10 string:bottom-right "string:$screen"
sleep 0.8
echo "k_shape=$(prop PieShape)" >>"$r"
"$TT_FAKE" key 106 sleep 200 key 106 sleep 200 key 106 sleep 300
echo "k_aim=$(prop AimedLabel)" >>"$r"
"$TT_FAKE" key 1 sleep 500
echo "k_open=$(prop IsOpen)" >>"$r"
# Unknown anchors and screens are refused and open nothing.
dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAnchored \
    int32:10 int32:10 string:sideways string: >/dev/null 2>"$h/anchor-error.txt" && echo "l_bad_anchor=accepted" >>"$r" || echo "l_bad_anchor=refused" >>"$r"
dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.SummonAnchored \
    int32:10 int32:10 string:top string:NoSuchScreen >/dev/null 2>>"$h/anchor-error.txt" && echo "l_bad_screen=accepted" >>"$r" || echo "l_bad_screen=refused" >>"$r"
sleep 0.3
echo "l_open=$(prop IsOpen)" >>"$r"

step 10
# 10. For strokes the other component draws itself: Menu() is the home menu
# as a menu document; Activate(path) runs a leaf here as choosing it would,
# and refuses unknown, dimmed and submenu paths without running anything.
call Menu >"$h/menu.json"
f=$(grep -c '"format": *"org.ticktock.menu"' "$h/menu.json"); v=$(grep -c '"version": *2[,}]' "$h/menu.json")
ids=$(grep -o '"id": *"[a-z]*"' "$h/menu.json" | sed 's/.*"\([a-z]*\)"$/\1/' | grep -x -E 'home|apps|windows|context|table|power|settings|music|favorites' | tr '\n' ',')
echo "m_menu=$f,$v,$ids" >>"$r"
# An icon the person chose for a favorite app (themes' [Icons][<pie>]) shows.
cp "$XDG_CONFIG_HOME/ticktockrc" "$h/ticktockrc.icons"
printf '\n[Icons][home.favorites]\napp:org.ticktock.Harbormaster=starred\n' >>"$XDG_CONFIG_HOME/ticktockrc"
echo "m_override=$(call Menu | tr -d ' \n' | grep -c '"icon":"starred"')" >>"$r"
cp "$h/ticktockrc.icons" "$XDG_CONFIG_HOME/ticktockrc"
echo "m_kind=$(call Menu | tr -d ' \n' | grep -o '"kind":"app"' | head -n 1)" >>"$r"
echo "m_bluetooth=$(grep -c -i bluetooth "$h/menu.json")" >>"$r"
# Every app item has an icon (the test apps name none).
echo "m_icons=$(tr -d ' \n' <"$h/menu.json" | grep -o '"icon":"application-x-executable"' | head -n 1)" >>"$r"
before=$(grep -c '^Harbor charts started' "$h/windows.log")
echo "m_power=$(call Activate string:power/lock),$(prop LastAction),$(prop IsOpen)" >>"$r"
echo "m_home_prefix=$(call Activate string:home/table),$(prop LastAction)" >>"$r"
echo "m_favorite=$(call Activate string:favorites/app:org.ticktock.Harbormaster),$(prop LastAction)" >>"$r"
sleep 1.5
echo "m_started=$(( $(grep -c '^Harbor charts started' "$h/windows.log") - before ))" >>"$r"
echo "m_refused=$(call Activate string:windows),$(call Activate string:power),$(call Activate string:no/such),$(call Activate string:),$(prop LastAction)" >>"$r"

step 10b
# 10b. Settings ▸ Input opens the page for the input in use (artbook 5.13,
# rule 1.5): the input layer's active input when it is chosen. The arrow keys
# make it the keyboard: Meta, Right, Esc; then Input is chosen.
meta_at 500 400
"$TT_FAKE" key 106 sleep 200 key 1 sleep 400
echo "o_input=$(call Activate string:settings/input),$(prop LastAction)" >>"$r"

step 11
# 11. Recent (maintainer decision, 2026-11-30): the apps launched above are
# in Plasma's activity history, so Recent holds Harbormaster, and choosing it
# there launches it. Only where the build reads the history.
if [ "${TICKTOCK_EXPECT_RECENT:-0}" = 1 ]; then
    sleep 1
    call Menu >"$h/menu-recent.json"
    # Recent's own items: from its id to the next slice's (All apps).
    echo "n_recent=$(sed -e 's/.*"id": *"recent"//' -e 's/"id": *"all".*//' "$h/menu-recent.json" | grep -o 'app:org.ticktock.Harbormaster' | head -n 1)" >>"$r"
    before=$(grep -c '^Harbor charts started' "$h/windows.log")
    echo "n_activate=$(call Activate string:apps/recent/app:org.ticktock.Harbormaster),$(prop LastAction)" >>"$r"
    sleep 1.5
    echo "n_started=$(( $(grep -c '^Harbor charts started' "$h/windows.log") - before ))" >>"$r"
else
    echo "n_recent=skipped" >>"$r"
fi

step 11b
# 11b. HS-01: windows with one title each stay reachable from the keyboard. A
# second "Harbor charts" window of its own makes sure there are two or more;
# Enter on the best match switches to one, then Down and Enter to another.
"$TT_TESTWIN" "Harbor charts" "$h/windows.log" org.ticktock.Harbormaster >"$h/harbor-extra.log" 2>&1 &
harbor_extra_pid=$!
sleep 1.5
harb_listed() { dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
    string:org.ticktock.Home string:Results 2>/dev/null | grep -c 'Harbor charts'; }
harb_search() {
    meta_at 500 400
    "$TT_FAKE" type harb sleep 1500
    for i in $(seq 1 40); do [ "$(harb_listed)" -ge 2 ] && break; sleep 0.25; done
    sleep 0.5
}
harb_active() { grep '^Harbor charts active ' "$h/windows.log" | tail -n 1 | awk '{print $NF}'; }
harb_search
echo "w_listed=$(harb_listed)" >>"$r"
"$TT_FAKE" key 28 sleep 1500
first=$(harb_active)
harb_search
"$TT_FAKE" key 108 sleep 600
echo "w_down=$(prop SelectedResult)" >>"$r"
"$TT_FAKE" key 28 sleep 1500
second=$(harb_active)
echo "w_other=$([ -n "$first" ] && [ -n "$second" ] && [ "$first" != "$second" ] && echo yes || echo "no:$first:$second")" >>"$r"
for i in 1 2; do [ "$(prop IsOpen)" = "boolean false" ] && break; "$TT_FAKE" key 1 sleep 500; done
kill "$harbor_extra_pid" 2>/dev/null

step 12
# 12. Windows opens the window overview once tick-tock-windows runs (here a
# stand-in that owns org.ticktock.Windows and logs its calls); until then,
# as in every step above, it is dimmed in its slot. Right, Right aims it
# (Apps, then Windows) and Enter chooses it.
"$TT_FAKEWINDOWS" "$h/overview.log" >"$h/fakewindows.log" 2>&1 &
fakewindows_pid=$!
pids="$pids $fakewindows_pid"
sleep 1
meta_at 500 400
call SliceLabels | tr '\n' '|' | sed 's/^/p_slices=/; s/$/\n/' >>"$r"
"$TT_FAKE" key 106 sleep 200 key 106 sleep 300
echo "p_aim=$(prop AimedLabel)" >>"$r"
"$TT_FAKE" key 28 sleep 800
echo "p_action=$(prop LastAction),$(prop IsOpen)" >>"$r"
echo "p_overview=$(cat "$h/overview.log" 2>/dev/null | tr '\n' '|')" >>"$r"

step 12a
# 12a. Context (rule 1.5) once the context pies run (the same stand-in owns
# org.ticktock.ContextPies): a click on it closes the home pie and asks for
# the context pie of what is where the home pie was, with the input in use
# (context-pies' ShowContextAt).
meta_at 500 400
click_on "$(slice_point Context)"
echo "k_action=$(prop LastAction),$(prop IsOpen)" >>"$r"
sleep 0.5
echo "k_call=$(grep '^ShowContextAt' "$h/overview.log")" >>"$r"
echo "k_close=$(prop LastClose)" >>"$r"
# Over nothing with a context pie (the stand-in has none at x = 300 and 301),
# Context asks the Table for the pie a right-click there gives (table#124's
# ShowTablePieAt); with no Table either (x = 301), nothing opens, logged.
"$TT_FAKEWINDOWS" --table "$h/overview.log" >/dev/null 2>&1 &
table_pid=$!
pids="$pids $table_pid"
for _ in $(seq 1 25); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.kde.plasmashell 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done
for x in 300 301; do
    meta_at $x 400
    click_on "$(slice_point Context)"
    sleep 0.8
done
kill $table_pid 2>/dev/null
echo "k_table=$(grep -c '^ShowContextAt 30[01] 400' "$h/overview.log"),$(grep '^ShowTablePieAt' "$h/overview.log" | tr '\n' '|')" >>"$r"
echo "k_table_log=$(grep -c "Context: the Table's pie at 300,400" "$h/app.log"),$(grep -c 'no Table pie at 301,400 either' "$h/app.log")" >>"$r"

aim() { for i in $(seq 1 10); do [ "$(prop AimedLabel)" = "$1" ] && return; "$TT_FAKE" key 106 sleep 250; done; }
step 12a0
# 12a0. Table also restarts The Timepiece (the escape hatch), here asked of the
# stand-in's systemd. Activate is the way the clock's fan runs it.
# Only a Timepiece that does not answer is restarted, and the Table is shown
# again once it is back: the stand-in's restart, like a real one, makes KWin
# leave the desktop, then puts org.ticktock.Timepiece on the bus (LW-04).
showing() { dbus-send --session --print-reply=literal --dest=org.kde.KWin /KWin org.freedesktop.DBus.Properties.Get \
    string:org.kde.KWin string:showingDesktop 2>/dev/null | sed 's/^ *variant *//; s/^ *//'; }
before=$(grep -c '^RestartUnit' "$h/overview.log")
call Activate string:table >/dev/null
sleep 3.5
echo "rt=$(( $(grep -c '^RestartUnit' "$h/overview.log") - before )),$(grep '^RestartUnit' "$h/overview.log" | tail -n 1)" >>"$r"
echo "rt_table=$(showing)" >>"$r"
before=$(grep -c '^RestartUnit' "$h/overview.log")
call Activate string:table >/dev/null
sleep 3
echo "rt_alive=$(( $(grep -c '^RestartUnit' "$h/overview.log") - before )),$(showing)" >>"$r"
dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.showDesktop boolean:false >/dev/null 2>&1
step 12a1
# 12a1. Every home slice from every input row KWin can fake (README, "Done
# when"): a mouse (or touchpad) click, the arrow keys and Enter, and a touch
# tap. A slice that stays open reports its depth, one that closes the pie
# what ran. Music starts the default music app and closes once it has started.
close_pie() { for i in 1 2 3; do [ "$(prop IsOpen)" = "boolean false" ] && return; "$TT_FAKE" key 1 sleep 500; done; }
outcome() {
    if [ "$(prop IsOpen)" = "boolean true" ]; then prop Depth | awk '{printf "open%s", $NF}'; else prop LastAction | awk '{printf "%s", $1}'; fi
}
for row in mouse keys touch; do
    line=""
    for slice in Apps Windows Context Table 'Power actions' Settings Music Favorites; do
        meta_at 500 400 300 # slice_point and aim below poll
        case $row in
        mouse) click_on "$(slice_point "$slice")" ;;
        touch) tap "$(slice_point "$slice")" ;;
        keys) aim "$slice"; "$TT_FAKE" key 28 sleep 800 ;;
        esac
        line="$line$slice:$(outcome);"
        close_pie
    done
    echo "sl_$row=$line" >>"$r"
done
# Back and out with the mouse: a click on the parent node goes back; a
# right-click goes back a level, then closes. By touch: a tap on the parent
# node goes back.
meta_at 500 400
click_on "$(slice_point 'Power actions')"
click_on "$(call NodePoint)" # it makes room for the submenu
echo "bk_node=$(outcome)" >>"$r"
click_on "$(slice_point 'Power actions')"
"$TT_FAKE" move 500 400 sleep 300 click right sleep 800
echo "bk_right=$(outcome)" >>"$r"
"$TT_FAKE" move 500 400 sleep 300 click right sleep 800
echo "bk_close=$(prop IsOpen)" >>"$r"
meta_at 500 400
tap "$(slice_point 'Power actions')"
tap "$(call NodePoint)"
echo "bk_tap=$(outcome)" >>"$r"
close_pie
step 12a2
# 12a2. The context trigger on an app's search result asks for its app-icon
# pie (context-pies' ShowAppActions; rules 2.17 and 2.18): here Shift+F10 on
# the selected best match, the game Ironwood (not running, so no window of
# it ranks first), which opens it at the field.
meta_at 500 400
"$TT_FAKE" type ironw sleep 1500
for i in $(seq 1 16); do [ "$(prop BestMatch)" = "Ironwood" ] && break; sleep 0.25; done
"$TT_FAKE" keydown 42 sleep 100 key 68 sleep 100 keyup 42 sleep 600
echo "w_action=$(prop LastAction)" >>"$r"
echo "w_call=$(grep '^ShowAppActions' "$h/overview.log")" >>"$r"
"$TT_FAKE" key 1 sleep 400 key 1 sleep 600
# LW-56: Esc at the top of that app pie asks home to come back
# (context-pies calls ReturnToSearch): the home pie opens with the search for
# "ironw" again, once; then there is nothing to come back to.
echo "w_return=$(call ReturnToSearch),$(prop SearchActive),$(prop Query),$(call ReturnToSearch)" >>"$r"
"$TT_FAKE" key 1 sleep 400 key 1 sleep 600

step 12a3
# 12a3. The context trigger on the open pie (tick-tock-input's item-context,
# the maintainer's decision of 2026-12-02): over an aimed app slice it asks
# for that app's app-icon pie, where the right-click was; over a slice that
# is no app, Back (rule 1.12). Favorites' Harbormaster by a right-click, then
# the Games reel's item at its marker (Ash, first A to Z) by Shift+F10, then
# Apps' Internet (a submenu) by a right-click.
meta_at 500 400
click_on "$(slice_point Favorites)"
pt=$(slice_point Harbormaster)
"$TT_FAKE" move $pt sleep 300 click right sleep 800
echo "y_fav=$(grep '^ShowAppActions org.ticktock.Harbormaster' "$h/overview.log" | sed 's/^ShowAppActions //'),$(prop LastAction | cut -d' ' -f1-2),pt=$pt" >>"$r"
"$TT_FAKE" key 1 sleep 400 key 1 sleep 600
# The reel from the keyboard: the arrows aim Apps, Enter opens it, the arrows
# aim Games, Enter opens its reel; Shift+F10 (-1, -1 from the keyboard) asks
# for the app pie of the item at the marker, at the reel.
meta_at 500 400
aim Apps; "$TT_FAKE" key 28 sleep 600
aim Games; "$TT_FAKE" key 28 sleep 800
echo "y_before=$(prop Control),$(prop Depth)" >>"$r"
# The controls know the input in use (controls#78's per-input momentum).
echo "y_input=$(prop ControlInput)" >>"$r"
"$TT_FAKE" keydown 42 sleep 100 key 68 sleep 100 keyup 42 sleep 800
echo "y_reel=$(prop Control),$(grep -c '^ShowAppActions org.ticktock.game.Ash' "$h/overview.log")" >>"$r"
# The reel's More corner orbit (controls#76): a click on it asks for the
# app-icon pie of the item at the marker, at the orbit.
more=$(prop ReelMore)
if [ "$more" = none ]; then
    echo "y_more=none" >>"$r"
else
    before=$(grep -c '^ShowAppActions' "$h/overview.log")
    [ -n "$more" ] && "$TT_FAKE" move $more sleep 300 click left sleep 800
    echo "y_more=$more,$(($(grep -c '^ShowAppActions' "$h/overview.log") - before)),$(grep '^ShowAppActions' "$h/overview.log" | tail -1 | cut -d' ' -f2-)" >>"$r"
fi
"$TT_FAKE" key 1 sleep 400 key 1 sleep 400 key 1 sleep 600
meta_at 500 400
click_on "$(slice_point Apps)"
pt=$(slice_point Internet)
"$TT_FAKE" move $pt sleep 300 click right sleep 800
echo "y_back=$(prop Depth),$(prop IsOpen),$(grep -c '^ShowAppActions' "$h/overview.log")" >>"$r"
"$TT_FAKE" key 1 sleep 600

step 12b
# 12b. The home pie remembers its own zoom, an accessibility setting kept per
# device (tick-tock-pie-engine docs/zoom.md), under the key "home": a size
# stored there is where the next summon starts, from Meta and from
# SummonAnchored, and Ctrl and = grows the open pie and stores its new size
# under "home" at once. The zoom goes again after (the file as it was, with
# [Home]), so the steps below start at the theme's size.
cp "$XDG_CONFIG_HOME/ticktockrc" "$h/ticktockrc.before"
printf '\n[Pie][Zoom]\nhome=1.25\n' >>"$XDG_CONFIG_HOME/ticktockrc"
meta_at 500 400
echo "z_meta=$(prop Zoom)" >>"$r"
"$TT_FAKE" keydown 29 sleep 100 key 13 sleep 100 keyup 29 sleep 600
echo "z_grown=$(prop Zoom),$(grep '^home=' "$XDG_CONFIG_HOME/ticktockrc")" >>"$r"
"$TT_FAKE" key 1 sleep 600
call SummonAnchored int32:640 int32:790 string:top string: >/dev/null
sleep 0.6
echo "z_anchored=$(prop Zoom)" >>"$r"
"$TT_FAKE" key 1 sleep 600
# A fan that is its own element (the home fan opened from The Timepiece)
# names its key with SummonAnchoredKeyed: it opens at that key's zoom, and
# zooming it stores there, never under "home". An empty key is "home".
printf '\n[Pie][Zoom]\ntimepiece/home=0.8\n' >>"$XDG_CONFIG_HOME/ticktockrc"
call SummonAnchoredKeyed int32:640 int32:790 string:top string: string:timepiece/home >/dev/null
sleep 0.6
echo "z_keyed=$(prop Zoom)" >>"$r"
"$TT_FAKE" keydown 29 sleep 100 key 13 sleep 100 keyup 29 sleep 600
echo "z_keyed_grown=$(prop Zoom),$(grep '^timepiece/home=' "$XDG_CONFIG_HOME/ticktockrc"),$(grep '^home=' "$XDG_CONFIG_HOME/ticktockrc")" >>"$r"
"$TT_FAKE" key 1 sleep 600
call SummonAnchoredKeyed int32:640 int32:790 string:top string: string: >/dev/null
sleep 0.6
echo "z_keyed_empty=$(prop Zoom)" >>"$r"
"$TT_FAKE" key 1 sleep 600
echo "z_keyed_bad=$(call SummonAnchoredKeyed int32:640 int32:790 string:up string: string:timepiece/home; prop IsOpen)" >>"$r"
cp "$h/ticktockrc.before" "$XDG_CONFIG_HOME/ticktockrc"

step 12c
# 12c. One pie at a time (tick-tock-pie-engine docs/one-pie.md): an open
# home pie owns org.ticktock.ActivePie, and when another pie opens anywhere in
# the session, it takes that name and the home pie closes as dismissed: the
# surface hides (and with it the keyboard), the global shortcuts are no longer
# blocked, nothing runs, and it does not come back. Another process taking the
# name stands in for that pie, with the pie open and with the search overlay
# up. Meta opens it again after.
take_pie() {
    dbus-send --session --print-reply --dest=org.freedesktop.DBus /org/freedesktop/DBus \
        org.freedesktop.DBus.RequestName string:org.ticktock.ActivePie uint32:2 >/dev/null 2>&1
    sleep 0.6
}
last=$(prop LastAction)
meta_at 500 400
echo "q_open=$(prop IsOpen),$(prop WindowVisible),$(prop ShortcutsBlocked),$(dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.ticktock.ActivePie 2>/dev/null | tr -d ' ')" >>"$r"
take_pie
echo "q_taken=$(prop IsOpen),$(prop WindowVisible),$(prop ShortcutsBlocked)" >>"$r"
sleep 1
echo "q_stays=$(prop IsOpen),$(prop WindowVisible),$([ "$(prop LastAction)" = "$last" ] && echo nothing-ran)" >>"$r"
meta_at 500 400
"$TT_FAKE" type harb sleep 1500
echo "q_search=$(prop IsOpen),$(prop SearchActive)" >>"$r"
take_pie
echo "q_search_taken=$(prop IsOpen),$(prop WindowVisible),$(prop SearchActive),$(prop ShortcutsBlocked),$([ "$(prop LastAction)" = "$last" ] && echo nothing-ran)" >>"$r"
meta_at 500 400
echo "q_again=$(prop IsOpen),$(prop WindowVisible),$(prop SearchActive)" >>"$r"
"$TT_FAKE" key 1 sleep 600

step 12c2
# 12c2. Meta over another component's open pie (here a stand-in that owns
# org.ticktock.ActivePie) is that pie's to close: the home pie does not open
# behind it (LW-74). Once it is gone, Meta opens home again.
"$TT_FAKEWINDOWS" --active-pie >/dev/null 2>&1 &
other_pie=$!
pids="$pids $other_pie"
sleep 0.8
summons=$(grep -c 'home pie at' "$h/app.log")
"$TT_FAKE" move 520 420 sleep 300 key 125 sleep 1500
echo "q_over_pie=$(prop IsOpen),$(( $(grep -c 'home pie at' "$h/app.log") - summons ))" >>"$r"
kill "$other_pie" 2>/dev/null; sleep 0.8
meta_at 500 400
echo "q_after_pie=$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 600

step 12d
# 12d. Search(text, x, y) over D-Bus (tick-tock-context-pies' text-selection
# pie, Look up: Search): the home pie opens at (x, y) and the overlay takes its
# place with the text typed in; Esc brings back the pie (rule 2.49); empty
# text is refused and opens nothing.
echo "x_search=$(call Search string:tidewatch int32:640 int32:300),$(prop IsOpen),$(prop SearchActive),$(prop Query),$(prop LastSummon)" >>"$r"
for i in $(seq 1 24); do [ "$(prop BestMatch)" = "Tide tables" ] && break; sleep 0.25; done
echo "x_best=$(prop BestMatch)" >>"$r"
"$TT_FAKE" key 1 sleep 600
echo "x_esc=$(prop SearchActive),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 600
echo "x_empty=$(call Search string: int32:640 int32:300)|$(prop IsOpen)" >>"$r"

step 12d2
# 12d2. ticktockrc [Home] TypeToSearch=false (rule 2.44's typing, check 6.4):
# a letter typed into the open pie starts no search; read at the next summon.
cp "$XDG_CONFIG_HOME/ticktockrc" "$h/ticktockrc.typing"
sed -i 's/^\[Home\]$/[Home]\nTypeToSearch=false/' "$XDG_CONFIG_HOME/ticktockrc"
meta_at 500 400
"$TT_FAKE" key 20 sleep 600
echo "x_off=$(prop SearchActive),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 600
cp "$h/ticktockrc.typing" "$XDG_CONFIG_HOME/ticktockrc"
meta_at 500 400
"$TT_FAKE" key 20 sleep 600
echo "x_on=$(prop SearchActive)" >>"$r"
"$TT_FAKE" key 1 sleep 600 key 1 sleep 600

step 12d3
# 12d3. ticktockrc [Layouts] home (tick-tock-themes, docs/pie-layouts.md): the
# next home menu is arranged by it, and without it is the default again.
cp "$XDG_CONFIG_HOME/ticktockrc" "$h/ticktockrc.layout"
printf '\n[Layouts]\nhome=item:settings,empty,item:power,folder:file:///srv/Maps\n' >>"$XDG_CONFIG_HOME/ticktockrc"
echo "l_set=$(call Menu | tr -d ' \n' | grep -c '"gap":true'),$(call Menu | tr -d ' \n' | grep -c '"id":"folder:file:///srv/Maps"'),$(call Menu | tr -d ' \n' | grep -c '"id":"music"')" >>"$r"
meta_at 500 400
echo "l_open=$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 600
cp "$h/ticktockrc.layout" "$XDG_CONFIG_HOME/ticktockrc"
echo "l_default=$(call Menu | tr -d ' \n' | grep -c '"id":"music"')" >>"$r"

step 12d4
# 12d4. SummonFromContext: the home hub leads back through ReopenLast(x, y)
# (needs tick-tock-pie-engine #52). Refused (x = 300), home stays open and the
# hub leads back no more. The pointer is on the context pie's hub, where the
# click that asks for home is (the session's held pointer would otherwise rest
# where meta_at left it, on one of home's slices).
"$TT_FAKE" move 640 300 sleep 200
echo "w_open=$(call SummonFromContext int32:640 int32:300 string:trip-photos.zip),$(prop IsOpen)" >>"$r"
sleep 1
echo "w_hub=$(prop HubDescription)" >>"$r"
"$TT_FAKE" move 640 300 sleep 300 click left sleep 800
echo "w_back=$(grep -c '^ReopenLast 640 300' "$h/overview.log"),$(prop IsOpen)" >>"$r"
"$TT_FAKE" key 1 sleep 600
# In a context pie's place: the answer comes once it is on the screen, after
# the 300 ms the other pie folds, and it leads back as well.
w_from=$(date +%s%N)
w_swap=$(call SwapFromContext int32:640 int32:300 string:trip-photos.zip int32:300)
w_took=$((($(date +%s%N) - w_from) / 1000000))
echo "w_swap=$w_swap,$(prop IsOpen),$([ "$w_took" -ge 300 ] && echo waited || echo "after $w_took ms"),$(prop HubDescription)" >>"$r"
"$TT_FAKE" key 1 sleep 600
call SummonFromContext int32:300 int32:300 string:gone.txt >/dev/null
"$TT_FAKE" move 300 300 sleep 300 click left sleep 800 click left sleep 800
echo "w_gone=$(grep -c '^ReopenLast 300 300' "$h/overview.log")" >>"$r"
"$TT_FAKE" key 1 sleep 600

step 12e
# 12e. Favorites over D-Bus (for tick-tock-context-pies' app-icon pie, Pin):
# IsFavorite reads the ring, SetFavorite adds an app at its end or removes
# it, stores it in ticktockrc [Home] FavoriteApps and sends FavoritesChanged;
# the next home menu has it. An unknown app or an empty id is refused.
dbus-monitor --session "type='signal',interface='org.ticktock.Home',member='FavoritesChanged'" >"$h/favorites-signals.log" 2>&1 &
monitor_pid=$!
pids="$pids $monitor_pid"
sleep 0.5
echo "f_is=$(call IsFavorite string:org.ticktock.Harbormaster),$(call IsFavorite string:org.ticktock.game.Ash.desktop)" >>"$r"
echo "f_add=$(call SetFavorite string:org.ticktock.game.Ash boolean:true),$(call IsFavorite string:org.ticktock.game.Ash),$(grep '^FavoriteApps=' "$XDG_CONFIG_HOME/ticktockrc")" >>"$r"
echo "f_menu=$(call Menu | tr -d ' \n' | grep -o '"id":"favorites".*' | grep -c 'app:org.ticktock.game.Ash')" >>"$r"
echo "f_again=$(call SetFavorite string:org.ticktock.game.Ash boolean:true)" >>"$r"
echo "f_remove=$(call SetFavorite string:org.ticktock.game.Ash boolean:false),$(call IsFavorite string:org.ticktock.game.Ash),$(grep '^FavoriteApps=' "$XDG_CONFIG_HOME/ticktockrc")" >>"$r"
echo "f_bad=$(call SetFavorite string:org.ticktock.NoSuchApp boolean:true)|$(call SetFavorite string: boolean:true)|$(call IsFavorite string:org.ticktock.NoSuchApp)" >>"$r"
sleep 0.5
kill $monitor_pid 2>/dev/null
echo "f_signals=$(grep -c 'member=FavoritesChanged' "$h/favorites-signals.log")" >>"$r"

step 12f
# 12f. "Search returns the same results as KRunner" (README, "Done when"):
# for several queries, the overlay's results (without the shell's own slices)
# are the same set as KRunner's own model, and each group keeps KRunner's
# order. One group can hold several of KRunner's categories (Applications
# holds "Applications" and "Global Shortcuts"). KRunner orders categories by
# their category relevance, and two that tie (both 50 there) come in either
# order, which can differ between the overlay's model and the probe's. So
# the order is KRunner's within each category, and between categories unless
# they tie.
# KRunner's own answer varies for some runners: a fresh model (the probe) can
# answer with or without Discover's krunner_appstream rows and the global
# shortcuts runner's (the Dell after its rebuild of 2026-12-11: "other" gave
# 8 rows, then 3). So each round asks the probe twice. Rows in both answers
# must be in the overlay; every overlay row must be in at least one; and the
# order is checked against an answer that holds all of the overlay's rows.
results() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home string:Results 2>/dev/null | sed 's/^ *variant *//; s/^ *//'
}
n=0
for query in harb tidewatch tide 2+3 iron other; do
    n=$((n + 1))
    call Search "string:$query" int32:640 int32:300 >/dev/null
    # A runner can answer more than a second after the others (Discover's
    # krunner_appstream on the Dell, its "Get ..." rows for "other"): the
    # probe waits for KRunner's answer to settle, the overlay's read below
    # only for a second without change. So a second round reads the overlay
    # again after the probe, when the late rows have had the probe's time to
    # arrive in it too. Rows the overlay really drops stay missing in both.
    for round in 1 2; do
        # Settled: unchanged for a second.
        last=""
        for i in $(seq 1 10); do sleep 1; now=$(results); [ -n "$now" ] && [ "$now" = "$last" ] && break; last=$now; done
        results | awk -F '\t' '$1 != "Home pie" && $2 !~ /^Search the web for/ && NF >= 2 { print $1 "\t" $2 "\t" $4 }' >"$h/cmp-overlay-$n.txt"
        for ask in a b; do
            for try in 1 2 3; do
                QT_FORCE_STDERR_LOGGING=1 "$TT_PROBE" "$query" >"$h/cmp-probe-$n.$round$ask.txt" 2>>"$h/probe-err.log"
                awk -F '\t' '$1 == "0" { print $7 }' "$h/cmp-probe-$n.$round$ask.txt" | sort -u >"$h/cmp-krunner-$n$ask.txt"
                [ -s "$h/cmp-krunner-$n$ask.txt" ] && break
                sleep 1
            done
        done
        set=no; order=no
        cut -f2 "$h/cmp-overlay-$n.txt" | sort -u >"$h/cmp-a.txt"
        # In both of KRunner's answers (b), in either (u).
        comm -12 "$h/cmp-krunner-${n}a.txt" "$h/cmp-krunner-${n}b.txt" >"$h/cmp-b.txt"
        sort -u "$h/cmp-krunner-${n}a.txt" "$h/cmp-krunner-${n}b.txt" >"$h/cmp-u.txt"
        [ -s "$h/cmp-b.txt" ] && [ -z "$(comm -23 "$h/cmp-b.txt" "$h/cmp-a.txt")" ] && [ -z "$(comm -23 "$h/cmp-a.txt" "$h/cmp-u.txt")" ] && set=yes
        # Each overlay row (group, text, category) is the first unused probe
        # row with its text and category; no earlier row of its group may
        # come after it in KRunner's answer, unless the two are of different
        # categories with the same category relevance.
        for ask in a b; do
            awk -F '\t' 'NR == FNR { if ($1 == "0") { n++; t[n] = $7; c[n] = $2; cr[n] = $3 } next }
                { for (i = 1; i <= n && (used[i] || t[i] != $2 || c[i] != $3); i++) ;
                  if (i > n) { bad = 1; next }
                  used[i] = 1
                  if ($1 != g) { m = 0; g = $1 }
                  for (k = 1; k <= m; k++) { j = seen[k]; if (j > i && !(c[j] != c[i] && cr[j] == cr[i])) bad = 1 }
                  seen[++m] = i }
                END { exit bad }' "$h/cmp-probe-$n.$round$ask.txt" "$h/cmp-overlay-$n.txt" && order=yes && break
        done
        echo "$query round $round: $set,$order" >>"$h/cmp-rounds.txt"
        [ "$set,$order" = yes,yes ] && break
        # What differed, for the log (CI keeps only the printed output and
        # the *.txt and *.log files).
        { echo "--- \"$query\" round $round: overlay (group, text, category), then KRunner's probe"
          cat "$h/cmp-overlay-$n.txt"; echo "-- probe, first answer"; cat "$h/cmp-probe-$n.${round}a.txt"
          echo "-- probe, second answer"; cat "$h/cmp-probe-$n.${round}b.txt"; } >>"$h/cmp-mismatch.txt"
    done
    echo "cmp_$query=$set,$order" >>"$r"
    call Search "string:" int32:640 int32:300 >/dev/null
    "$TT_FAKE" key 1 sleep 500 key 1 sleep 600
    close_pie
done
step 13
# 13. Giving back: on SIGTERM (logout) tick-tock-home gives Meta back to the
# launcher and Meta+T to Edit Tiles, and leaves its own shortcut empty. After
# a crash (SIGKILL), its record stays; --give-back-shortcuts does nothing in
# the Tick-Tock session and gives them back in a plain Plasma session.
describe() { "$TT_APP" --describe-shortcuts 2>/dev/null | tr '\n' '|'; }
kill -TERM "$app_pid"; sleep 2
echo "s_exit=$(describe)" >>"$r"
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 "$TT_APP" >"$h/app2.log" 2>&1 &
app_pid=$!
pids="$pids $app_pid"
sleep 3
kill -KILL "$app_pid"; sleep 1
echo "s_crash=$(describe)" >>"$r"
PLASMA_DEFAULT_SHELL=org.ticktock.desktop "$TT_APP" --give-back-shortcuts
echo "s_ticktock=$(describe)" >>"$r"
PLASMA_DEFAULT_SHELL= "$TT_APP" --give-back-shortcuts
echo "s_plain=$(describe)" >>"$r"

step 14
# 14. Global shortcuts are blocked only while a pie is open, and never stay
# blocked: after the safety timeout with no input (2 s here instead of a
# minute) they are unblocked and the pie stays open; the next input blocks
# them again. A crash with the pie open restarts tick-tock-home (KCrash),
# which unblocks them at start.
# The crashed run is undumpable (see the top of this file).
ulimit -c 0
owner() { dbus-send --session --print-reply=literal --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID string:org.ticktock.Home 2>/dev/null | awk '{print $NF}'; }
LD_PRELOAD="$TT_NOCORE${LD_PRELOAD:+:$LD_PRELOAD}" TICKTOCK_NO_CORE_LOG=1 KDE_DEBUG=1 \
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 TICKTOCK_HOME_BLOCK_TIMEOUT_MS=2000 TICKTOCK_HOME_TEST_CRASH=1 QT_FORCE_STDERR_LOGGING=1 "$TT_APP" >"$h/app3.log" 2>&1 &
app_pid=$!
pids="$pids $app_pid"
for i in $(seq 1 50); do [ -n "$(owner)" ] && break; sleep 0.2; done
sleep 1
echo "u_closed=$(prop ShortcutsBlocked)" >>"$r"
meta_at 500 400
echo "u_open=$(prop IsOpen),$(prop ShortcutsBlocked)" >>"$r"
sleep 3
echo "u_idle=$(prop IsOpen),$(prop ShortcutsBlocked)" >>"$r"
"$TT_FAKE" key 106 sleep 400
for _ in $(seq 1 20); do [ "$(prop ShortcutsBlocked)" = "boolean true" ] && break; sleep 0.25; done
echo "u_input=$(prop IsOpen),$(prop ShortcutsBlocked)" >>"$r"
# A real fault, not `kill -SEGV`: without DrKonqi (CI images) KCrash's handler
# returns from a signal sent by kill and the process lives on. KCrash does not
# restart a process that crashes within about 10 s of starting, so each crash
# waits 11 s after the start.
# (--print-reply: without it the call is not delivered before dbus-send exits.)
# Before each crash, that it will leave no core: the preload ran in that very
# process (KCrash's restarts inherit it), and the kernel made the files in its
# /proc entry root's, as for any undumpable process.
crash() { # PID
    echo "$1 at $(date +%s) logged=$(grep -c "tick-tock-no-core: pid $1 core limit 0, undumpable" "$h/app3.log") proc_owner=$(stat -c %u "/proc/$1/status" 2>/dev/null) me=$(id -u)" >>"$h/crashed.txt"
    sleep 11; date +%s.%N >"$h/crash-sent"; dbus-send --session --print-reply --dest=org.ticktock.Home /Home org.ticktock.Home.CrashForTest >>"$h/crash.log" 2>&1 & }
# Seconds since the last crash was sent: how long a restart took to own
# org.ticktock.Home again (Phase 7.2: back within 5 s).
since() { awk -v now="$(date +%s.%N)" '{ printf "%.1f", now - $1 }' "$h/crash-sent" 2>/dev/null; }
echo "note: the next \"Segmentation fault\" line is this test's own CrashForTest, to see KCrash restart the app" >&2
crash "$app_pid"
new=""
for i in $(seq 1 60); do new=$(owner); [ -n "$new" ] && [ "$new" != "$app_pid" ] && break; new=""; sleep 0.25; done
back="$([ -n "$new" ] && since)"
sleep 1
echo "u_restarted=$([ -n "$new" ] && echo yes || echo no),$(prop IsOpen),$(prop ShortcutsBlocked)" >>"$r"
# One real action on the restarted app (Phase 7.2): Meta opens the home pie at
# the pointer, and Esc closes it.
if [ -n "$new" ]; then
    meta_at 700 300
    after="$(prop IsOpen),$(prop LastSummon)"
    "$TT_FAKE" key 1 sleep 600
    echo "u_after=$after,$(prop IsOpen)" >>"$r"
fi
step 15
# 15. A crash loop stays down (Phase 7.2): KCrash restarts the app, and the
# restarted run records its start in $XDG_RUNTIME_DIR/tick-tock/*.crashes; at the
# 3rd restart within 60 s it no longer arms the restart. Crash it again and
# again: restarts 2 and 3 come back, the 4th crash stays down.
loop=""
cur="$new"
for n in 2 3 4; do
    [ -n "$cur" ] || break
    crash "$cur"
    nxt=""
    for i in $(seq 1 80); do nxt=$(owner); [ -n "$nxt" ] && [ "$nxt" != "$cur" ] && break; nxt=""; sleep 0.25; done
    loop="$loop${loop:+,}$([ -n "$nxt" ] && echo up || echo down)"
    [ -n "$nxt" ] && back="$back,$(since)"
    cur="$nxt"
done
sleep 1
echo "u_loop=$loop,$(grep -c . "$XDG_RUNTIME_DIR/tick-tock/tick-tock-home.crashes" 2>/dev/null)" >>"$r"
echo "u_back=$back" >>"$r"
[ -n "$cur" ] && kill -TERM "$cur" 2>/dev/null

# The trap kills what is left by pid (the stand-in outlives the session's bus).
step end
exit 0
SESSION
chmod +x "$home/session.sh"

# The nested session's cap: under ctest's TIMEOUT of 900 s (tests/CMakeLists.txt),
# with room for what runs after it. A session past 540 s warns (in the output
# and as s_took), so a drift shows before a slower runner reaches the cap.
cap=780
session_start=$(date +%s)
TT_DESCRIPTOR="$(cd "$(dirname "$0")/../.." && pwd)/src/host/homeapp/home.json" TT_GDB="${TICKTOCK_GDB:-}" TT_WAYLAND_DEBUG="${TICKTOCK_WAYLAND_DEBUG:-0}" TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" TT_PROBE="$PROBE" TT_FAKEWINDOWS="$FAKEWINDOWS" TT_NOCORE="$NOCORE" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE \
KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout "$cap" dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1
session_rc=$?
took=$(($(date +%s) - session_start))
kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null # what outlived the session
# Nothing of this run may outlive it (IN-18: stand-ins held the Dell's lock).
sleep 1
left=0
for p in $(pgrep -u "$(id -u)"); do
    tr '\0' '\n' <"/proc/$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$home/runtime" && [ "$(cat /proc/$p/comm 2>/dev/null)" != drkonqi ] && left=$((left + 1))
done
# A restarted run of step 14 is undumpable, so its environ is unreadable: a
# tick-tock-home of ours whose /proc entry is root's is one (the live
# session's own is dumpable).
if [ "$(id -u)" != 0 ]; then
    for p in $(pgrep -u "$(id -u)" -x tick-tock-home); do
        [ "$(stat -c %u "/proc/$p/status" 2>/dev/null)" = 0 ] && left=$((left + 1))
    done
fi
echo "z_left=$left" >>"$home/result"
echo "s_took=$took,$session_rc" >>"$home/result"
[ "$took" -gt 540 ] && echo "warning: the nested session took $took s, past 540 s of its $cap s cap (ctest's TIMEOUT: 900 s)"

# Step 14's crashes: how many, how many loaded no-core, how many were
# undumpable. Where systemd-coredump runs, it has no entry for any of them (an
# entry, even with no core stored, is what starts DrKonqi in the real
# session); elsewhere (CI containers) there is nothing to ask.
c="$home/crashed.txt"
echo "v_crashes=$(grep -c . "$c" 2>/dev/null),$(grep -c ' logged=1 ' "$c" 2>/dev/null),$(grep -c ' proc_owner=0 ' "$c" 2>/dev/null)" >>"$home/result"
since=$(sed -n '1s/^[0-9]* at \([0-9]*\) .*/\1/p' "$c" 2>/dev/null)
if [ -n "$since" ] && command -v coredumpctl >/dev/null 2>&1 && [ -d /run/systemd/system ] && grep -q systemd-coredump /proc/sys/kernel/core_pattern; then
    sleep 3
    entries=0
    for p in $(sed -n 's/^\([0-9]*\) at .*/\1/p' "$c"); do
        entries=$((entries + $(coredumpctl --no-pager list --no-legend --since="@$((since - 1))" "$p" 2>/dev/null | grep -c .)))
    done
    echo "v_core_entries=$entries" >>"$home/result"
else
    echo "v_core_entries=n/a" >>"$home/result"
fi

# A crash may leave this build's drkonqi behind: only those started with this run's runtime dir.
for p in $(pgrep -x drkonqi); do tr '\0' '\n' <"/proc/$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$home/runtime" && kill "$p" 2>/dev/null; done
echo "--- result"; cat "$home/result" 2>/dev/null
echo "--- overlay for \"harb\""; cat "$home/results-harb.txt" 2>/dev/null; echo
echo "--- KRunner for \"harb\""; cat "$home/krunner-harb.txt" 2>/dev/null
echo "--- overlay for \"tidewatch\""; cat "$home/results-tidewatch.txt" 2>/dev/null; echo
if [ -s "$home/steps.txt" ]; then
    echo "--- the slowest steps, in seconds ($(awk 'NR == 1 { a = $1 } { b = $1 } END { printf "%.0f", b - a }' "$home/steps.txt") in the session)"
    awk 'NR > 1 { printf "%6.1f  %s\n", $1 - t, s } { t = $1; s = $2 }' "$home/steps.txt" | sort -rn | head -n 8
fi
[ -s "$home/cmp-mismatch.txt" ] && { echo "--- KRunner comparisons that differed"; cat "$home/cmp-mismatch.txt"; }
ok=1
[ "$session_rc" = 124 ] && { echo "FAIL: the nested session reached its $cap s cap and was stopped; the steps after that did not run"; ok=0; }
check() { grep -q "^$1" "$home/result" 2>/dev/null || { echo "FAIL: $2"; ok=0; }; }
check 'a_summon=500,400$' "Meta did not open the home pie at the pointer (500,400)"
check "a_apps=Apps: [1-9][0-9]* apps from KDE's" "Apps did not come from KDE's application menu (plasma-applications.menu)"
check 'z_left=0$' "processes of this run outlived it"
check 'a_retry=0$' "the first Meta did not open the home pie without a retry"
check 'g3_best=Favorites$' "the search did not find the Favorites ring (LW-57)"
check 'g3_ring=boolean false,boolean true,int32 2$' "Enter on a ring found by the search did not bring back the pie open there (LW-57)"
check 'a_first_meta=.*,ok$' "the first Meta was more than 1.5 times slower than the next ones (HS-13)"
if grep -q '^a_warm=no warm-up$' "$home/result"; then
    echo "note: this pie engine has no rehearsal, so no warm-up; the first frame's time is not checked"
else
    check 'a_warm=warmed up in [0-9]* ms (drawn)$' "the home ring was not warmed up at start (HS-13)"
    check 'a_first_frame=.*,ok$' "the first pie's first frame came more than 1.5 times later than the next ones' (HS-13)"
fi
check 'a_open=.*true' "Meta did not open the home pie"
check 'a_files=\(org.kde.dolphin\|no-dolphin\)$' "Apps > Files is not the session's file manager, Dolphin (HS-16)"
check 'a_shape=full [0-9.]* 500,400 hub' "the first home pie was not drawn whole at the pointer (500,400)"
check 'o_moved=,renamed,FavoriteApps=org.ticktock.Harbormaster,org.ticktock.Tidewatch$' "the old tick-tock-homerc was not moved into ticktockrc [Home]"
check 'q_open=boolean true,boolean true,boolean true,booleantrue$' "an open home pie does not own org.ticktock.ActivePie"
check 'q_taken=boolean false,boolean false,boolean false$' "the home pie did not close and let go when another pie opened"
check 'q_stays=boolean false,boolean false,nothing-ran$' "the home pie ran something or came back after another pie opened"
check 'q_search=boolean true,boolean true$' "typing did not bring up the search overlay"
check 'q_search_taken=boolean false,boolean false,boolean false,boolean false,nothing-ran$' "the search overlay did not close when another pie opened"
check 'q_again=boolean true,boolean true,boolean false$' "Meta did not open the home pie again after another pie had opened"
check 'q_over_pie=boolean false,0$' "Meta over another component's open pie opened the home pie behind it (LW-74)"
check 'q_after_pie=boolean true$' "Meta did not open the home pie once the other pie was gone (LW-74)"
check 'r_games=reel,boolean true$' "Apps > Games (nine) did not open as the A to Z reel"
check 'r_letter=boolean false,reel$' "a letter typed over the A to Z reel started a search (LW-53)"
check 'r_letter_pick=app.launch app=org.ticktock.game.Elm$' "the letter E did not spin the reel to Elm (LW-53)"
if grep -q '^r_slide=none$' "$home/result"; then
    echo "note: these controls have no slide that keeps the pointer (ownsPointer); not checked"
else
    check 'r_slide=reel,boolean false,0$' "a right-click, a letter, Shift+F10 or the wheel got through during a slide round the reel's letters"
    check 'r_slide_pick=app.launch app=org.ticktock.game.Elm$' "the slide from A to E did not land the reel on Elm"
fi
check 'r_pick=app.launch app=org.ticktock.game.Ash,,boolean false$' "Enter on the reel did not launch the first game A to Z"
check 'r_wheel=app.launch app=org.ticktock.game.[B-Z]' "scrolling did not turn the reel in the home pie opened by Meta"
check 'r_all=reel$' "All apps did not open as the A to Z reel"
check 'r_back=,int32 2,boolean true$' "Esc did not close the reel back to the Apps ring"
check 'x_search=boolean true,boolean true,boolean true,tidewatch,640,300$' "Search over D-Bus did not open the overlay with the text at 640,300"
check 'x_best=Tide tables$' "Search over D-Bus did not find the open window"
check 'x_esc=boolean false,boolean true$' "Esc after Search did not bring back the home pie"
check 'x_empty=|boolean false$' "Search with empty text opened something"
check 'x_off=boolean false,boolean true$' "typing started a search with TypeToSearch=false"
check 'x_on=boolean true$' "typing did not start a search with TypeToSearch back at its default"
check 'l_set=1,1,0$' "the home menu did not follow ticktockrc [Layouts] home"
check 'l_open=boolean true$' "the arranged home pie did not open"
check 'l_default=1$' "the home menu is not the default again without [Layouts] home"
check 'w_open=boolean true,boolean true$' "SummonFromContext did not open the home pie"
check 'w_swap=boolean true,boolean true,waited,.*trip-photos.zip' "SwapFromContext did not open the home pie in a context pie's place, or answered too early"
check 'w_hub=← trip-photos.zip$' "the home hub did not read \"← trip-photos.zip\" when opened from a context pie"
check 'w_back=1,boolean true$' "the home hub did not ask context pies to reopen"
check 'w_gone=1$' "the hub led back again after ReopenLast refused"
check 'k_action=home.context at=500,400 input=[a-z]*,boolean false$' "Context did not close the home pie and ask for the context pie at 500,400"
check 'k_call=ShowContextAt 500 400 [a-z][a-z]* home=' "Context did not call org.ticktock.ContextPies ShowContextAt(500, 400, input)"
check 'k_table=2,ShowTablePieAt 300 400|ShowTablePieAt 301 400|$' "Context over nothing with a context pie did not ask the Table for its pie there (ShowTablePieAt)"
check 'k_table_log=1,1$' "Context did not log the Table's pie, or nothing at all, after the context pies had none"
check 'k_close=swap$' "the home pie did not close with the Swap reason when Context opened (F-04)"
check 'f_is=boolean true,boolean false$' "IsFavorite did not read the Favorites ring"
check 'f_add=boolean true,boolean true,FavoriteApps=org.ticktock.Harbormaster,org.ticktock.Tidewatch,org.ticktock.game.Ash$' "SetFavorite did not add the app at the end of the ring in ticktockrc"
check 'f_menu=1$' "the home menu's Favorites did not show the added app"
check 'f_again=boolean true$' "SetFavorite on a favorite did not keep it"
check 'f_remove=boolean false,boolean false,FavoriteApps=org.ticktock.Harbormaster,org.ticktock.Tidewatch$' "SetFavorite did not remove the app"
check 'f_bad=||boolean false$' "SetFavorite took an unknown app or an empty id"
check 'f_signals=2$' "FavoritesChanged was not sent once per change"
check 'w_action=app.actions app=org.ticktock.game.Ironwood at=500,400$' "Shift+F10 on Ironwood's result did not ask for its app-icon pie at the field"
check 'w_call=ShowAppActions org.ticktock.game.Ironwood 500 400$' "Shift+F10 on an app's result did not call ShowAppActions(app, 500, 400)"
check 'w_return=boolean true,boolean true,ironw,boolean false$' "ReturnToSearch did not bring back the search for the app pie's row once (LW-56)"
check 'y_fav=org.ticktock.Harbormaster [0-9]* [0-9]*,app.actions app=org.ticktock.Harbormaster,' "a right-click on Favorites' Harbormaster did not ask for its app-icon pie"
check 'y_reel=reel,1$' "Shift+F10 on the Games reel did not ask for the app-icon pie of the item at its marker"
grep -q '^y_input=none$' "$home/result" || check 'y_input=keyboard$' "the controls were not told the input in use (the keyboard, for the reel opened from it)"
# The orbit's point, one call, for a game at that point; "none" only with controls older than #76.
if grep -q '^y_more=none$' "$home/result"; then
    echo "note: these controls have no reel More orbit (tick-tock-controls#76); not checked"
else
    more_at=$(sed -n 's/^y_more=\([0-9]* [0-9]*\),.*/\1/p' "$home/result")
    check "y_more=$more_at,1,org.ticktock.game.[A-Za-z]* $more_at\$" "a click on the reel's More orbit did not ask for the app-icon pie of the item at the marker, at the orbit"
fi
# Every app-icon pie asked for so far: three, and the More orbit's (y_more) where the controls have it.
calls=3; grep -q '^y_more=none$' "$home/result" || calls=4
check "y_back=int32 1,boolean true,$calls\$" "a right-click on a slice that is no app did not go back a level"
check 'rt=1,RestartUnit app-org.ticktock.Timepiece@autostart.service replace$' "Table did not ask systemd to restart The Timepiece that did not answer"
check 'rt_table=boolean true$' "the desktop was not shown again after The Timepiece came back (LW-04)"
check 'rt_alive=0,boolean true$' "Table restarted The Timepiece that answers, or the desktop did not stay shown (LW-04)"
want='Apps:open2;Windows:windows.overview;Context:home.context;Table:home.table;Power actions:open2;Settings:open2;Music:music.open;Favorites:open2;'
check "sl_mouse=$want\$" "not every home slice works with the mouse"
check "sl_touch=$want\$" "not every home slice works by touch"
check "sl_keys=$want\$" "not every home slice works from the keyboard"
check 'bk_node=open1$' "a click on the parent node did not go back"
check 'bk_right=open1$' "a right-click did not go back a level"
check 'bk_close=boolean false$' "a right-click at the top level did not close the pie"
check 'bk_tap=open1$' "a tap on the parent node did not go back"
for query in harb tidewatch tide 2+3 iron other; do
    check "cmp_$(echo "$query" | sed 's/+/[+]/')=yes,yes\$" "the results for \"$query\" are not KRunner's, in its order"
done
check 'm_override=1$' "an icon override on a favorite app did not show"
check 'm_kind="kind":"app"$' "app items do not say they are apps"
check 'm_bluetooth=0$' "Menu() still has a Bluetooth item"
check 'm_icons="icon":"application-x-executable"$' "an app without an icon did not get the generic one"
for way in meta clock; do
    check "fan_$way=Power actions|Settings|Table|Music|Favorites|Apps|Context|Windows|\$" "the home fan ($way) is not in the fan order"
done
check 'a_slices=Apps|Windows (dimmed)|Context (dimmed)|Table|Power actions|Settings|Music|Favorites$' "the home pie's eight slices are not in order"
check 'b_search=.*true' "typing did not open the search overlay"
check 'b_query=harb$' "the query is not what was typed"
check 'b_best=Harbormaster$' "Harbormaster is not the best match"
check 'b_same_as_krunner=yes' "the overlay's results differ from KRunner's"
check 'b_open_after_enter=.*false' "Enter did not close the overlay"
check 'b_action=search Applications: Harbormaster$' "Enter did not run the best match"
check 'b_started=[1-9]' "Harbormaster did not start"
check 'c_best=Tide tables$' "the open window does not rank above its app"
check 'c_first=Open windows|Tide tables$' "the open windows group is not first"
check 'c_tide_last=Tide tables active [0-9]*$' "Enter did not switch to the open window"
check 'w_down=int32 1$' "HS-01: Down from the best match did not stay on the second result"
check 'w_other=yes' "HS-01: Down and Enter did not switch to another window of the same title"
check 'c_tide_started=1$' "Enter started a second Tidewatch"
check 'd_search=.*true' "typing t did not open the overlay"
check 'd_after_one=.*true,$' "Backspace on the first letter closed the field"
check "d_restored=.*false,.*true,$(grep '^d_aim=' "$home/result" | cut -d= -f2)\$" "Backspace on the empty field did not bring back the pie with its aim"
check "d_esc=.*false,.*true,$(grep '^d_aim=' "$home/result" | cut -d= -f2)\$" "Esc did not bring back the pie with its aim"
check 'd_aim=.' "the arrow keys aimed nothing"
check 'd_second_esc=.*false' "a second Esc did not close the pie"
check 'd_meta_closes=boolean false,.*,hidden$' "Meta tapped in the open home pie did not close it (HS-18), or the input area stayed shown (IN-15)"
check 't_input=touch shown$' "the engine was not told the touch screen is the input in use (IN-1)"
check 'd_meta_closes_search=boolean false,boolean false$' "Meta tapped over the search did not close it (HS-18)"
check 'e_action=home.table$' "the flick and click did not choose Table"
check 'f_aim=Power actions$' "the arrow keys did not step to Power actions"
check 'f_depth=.* 2$' "Enter did not open the Power actions ring"
check 'f_ring_aim=Lock$' "Right did not aim Lock"
check 'f_action=power.lock$' "Enter did not choose Lock"
check 'g_action=home.table$' "Meta+T did not quick-select Table"
check 'g2_search=.*true' "typing x did not open the overlay"
check 'g2_after=.*false,.*true,.* 2$' "Meta+P in the overlay did not bring back the pie with Power actions open"
check 'i_best=5$' "a sum did not answer as the best match"
check 'i_after=.*false,search copied: 5$' "Enter did not copy the answer and close"
check 'h_action=app.launch app=org.ticktock.Harbormaster$' "the stroke through Favorites did not launch its first app"
check 'h_started=2$' "Harbormaster did not start from Favorites"
check 'j_shape=edge-fan 270 640,790 hubless ' "SummonAnchored top did not open a hubless half fan at its apex"
check 'j_summon=640,790 top$' "SummonAnchored did not record its point"
check 'j_slices=Power actions|Settings|Table|Music|Favorites|Apps|Context (dimmed)|Windows (dimmed)$' "the anchored fan's slices are not in the fan order"
check 'j_action=home.table$' "a flick and click in the anchored fan did not choose Table"
check 'j_open=.*false' "the anchored fan did not close after a choice"
check 'k_shape=corner-fan 90 10,10 hubless ' "SummonAnchored bottom-right on a named screen did not open a hubless quarter fan"
check 'k_aim=Table$' "the arrow keys did not aim in the anchored fan"
check 'k_open=.*false' "Esc did not close the anchored fan"
check 'l_bad_anchor=refused' "an unknown anchor was accepted"
check 'l_bad_screen=refused' "an unknown screen was accepted"
check 'l_open=.*false' "a refused SummonAnchored opened the pie"
check 'm_menu=1,1,home,apps,.*windows,context,table,power,settings,music,favorites,$' "Menu() is not the home menu as a version 2 document"
check 'm_power=.*true,power.lock,.*false$' "Activate(power/lock) did not run Lock (dry) without opening the pie"
check 'm_home_prefix=.*true,home.table$' "Activate(home/table) did not run Table"
check 'm_favorite=.*true,app.launch app=org.ticktock.Harbormaster$' "Activate did not launch a favorite"
check 'm_started=1$' "Activate did not start Harbormaster"
check 'm_refused=.*false,.*false,.*false,.*false,app.launch app=org.ticktock.Harbormaster$' "Activate ran a dimmed, submenu or unknown path"
# Input is dimmed where no input settings page is installed: then refused.
if grep -q '^o_input=.*true' "$home/result"; then
    check 'o_input=.*true,settings.input input=keyboard module=kcm_[a-z]*$' "Settings > Input did not open the page for the keyboard in use"
else
    echo "note: no input settings page is installed here; Settings > Input is dimmed"
    check 'o_input=.*false,' "Settings > Input ran while dimmed"
fi
check 'p_slices=Apps|Windows|Context|Table|Power actions|Settings|Music|Favorites$' "Windows and Context are not enabled while tick-tock-windows and the context pies run"
check 'p_aim=Windows$' "the arrow keys did not aim Windows"
check 'p_action=windows.overview,.*false$' "choosing Windows did not run the window overview and close"
check 'p_overview=ShowOverview home|$' "Windows did not call org.ticktock.Windows ShowOverview(home)"
check 't_tap=home.table,.*false$' "a tap on Table did not choose it"
check 't_ring=int32 2,.*true$' "a tap on Power actions did not open its ring"
check 't_hold=int32 1,.*true$' "a touch hold did not go back a level"
check 't_lock=power.lock,.*false$' "taps on Power actions and Lock did not choose Lock"
check 'z_meta=home 1\.25$' "Meta did not open the home pie at the zoom remembered under \"home\""
check 'z_grown=home 1\.\(4\|39\)[0-9]*,home=1\.\(4\|39\)[0-9]*$' "Ctrl+= did not grow the home pie and store it under \"home\" at once"
check 'z_anchored=home 1\.\(4\|39\)[0-9]*$' "SummonAnchored did not open at the home pie's remembered zoom"
check 'z_keyed=timepiece/home 0\.8$' "SummonAnchoredKeyed did not open at the zoom remembered under its key"
check 'z_keyed_grown=timepiece/home 0\.89[0-9]*,timepiece/home=0\.89[0-9]*,home=1\.\(4\|39\)[0-9]*$' "zooming the keyed fan did not store under its own key alone"
check 'z_keyed_empty=home 1\.\(4\|39\)[0-9]*$' "SummonAnchoredKeyed with an empty key did not open as the home pie"
check 'z_keyed_bad=boolean false$' "SummonAnchoredKeyed opened with an unknown anchor"
# Either order of the launcher's keys is its own (KWin 6.6 gives them back as
# Alt+F1, Meta).
# Klipper's Meta+V (clipboard reel, 2026-12-24) is not registered in the test: empty.
given='plasmashell/activate application launcher=\(Meta,Alt+F1\|Alt+F1,Meta\)|kwin/Edit Tiles=Meta+T|org.kde.klipper/show-on-mouse-pos=|'
# Before: the launcher holds Meta and Edit Tiles Meta+T. KWin 6.6 then gives
# the home's script nothing; KWin 6.8 lets it hold Meta as well (as the Dell's
# kglobalshortcutsrc shows on 6.7), and Meta still does not reach it there.
check "s_before=kwin/tick-tock-home=\(Meta\)\?|kwin/tick-tock-clipboard=\(Meta+V\)\?|$given" "the test did not start like the Dell (Plasma's launcher holding Meta, Edit Tiles Meta+T)"
check 's_after=kwin/tick-tock-home=Meta|kwin/tick-tock-clipboard=Meta+V|plasmashell/activate application launcher=Alt+F1|kwin/Edit Tiles=|org.kde.klipper/show-on-mouse-pos=|' "tick-tock-home did not take Meta and Meta+T"
check "s_exit=kwin/tick-tock-home=|kwin/tick-tock-clipboard=|$given" "SIGTERM did not give Meta and Meta+T back"
check 's_crash=kwin/tick-tock-home=Meta|kwin/tick-tock-clipboard=Meta+V|plasmashell/activate application launcher=Alt+F1|' "the crashed run did not hold Meta"
check 's_ticktock=kwin/tick-tock-home=Meta|kwin/tick-tock-clipboard=Meta+V|plasmashell/activate application launcher=Alt+F1|' "--give-back-shortcuts acted in the Tick-Tock session"
check "s_plain=kwin/tick-tock-home=|kwin/tick-tock-clipboard=|$given" "--give-back-shortcuts did not give Meta and Meta+T back in a plain session"
check 'u_closed=.*false$' "global shortcuts were blocked with no pie open"
check 'u_open=.*true,.*true$' "opening the pie did not block global shortcuts"
check 'u_idle=.*true,.*false$' "the safety timeout did not unblock global shortcuts"
check 'u_input=.*true,.*true$' "input after the timeout did not block global shortcuts again"
check 'v_crashes=\([1-9][0-9]*\),\1,' "a run crashed on purpose had not loaded ticktock-home-no-core (core limit 0, undumpable)"
check 'v_crashes=\([1-9][0-9]*\),[0-9]*,\1$' "a run crashed on purpose was still dumpable (its /proc/PID/status not root's)"
check 'v_core_entries=\(0\|n/a\)$' "a crash on purpose left a systemd-coredump entry (and with it a DrKonqi notification)"
if [ "${TICKTOCK_EXPECT_KCRASH:-0}" = 1 ]; then
    check 'v_crashes=4,' "step 14 did not crash tick-tock-home 4 times (once, then each of 3 restarts)"
    check 'u_restarted=yes,.*false,.*false$' "tick-tock-home was not restarted after a crash with global shortcuts unblocked"
    check 'u_loop=up,up,down,3$' "a crash loop did not stay down after 3 restarts within 60 s (or a restart was missing)"
    check 'u_after=boolean true,700,300,boolean false$' "the restarted tick-tock-home did not open the home pie on Meta and close it on Esc"
    u_back=$(sed -n 's/^u_back=//p' "$home/result")
    echo "$u_back" | awk -F, '{ if (NF != 3) exit 1; for (i = 1; i <= NF; i++) if ($i == "" || $i + 0 > 5) exit 1 }' ||
        { echo "FAIL: a restart after a crash took more than 5 s or did not come (u_back=$u_back, seconds per restart)"; ok=0; }
fi
if [ "${TICKTOCK_EXPECT_RECENT:-0}" = 1 ]; then
    check 'n_recent=app:org.ticktock.Harbormaster$' "Recent does not hold the app launched before"
    check 'n_activate=.*true,app.launch app=org.ticktock.Harbormaster$' "Activate did not run Harbormaster from Recent"
    check 'n_started=1$' "Harbormaster did not start from Recent"
fi
if [ "$ok" = 1 ]; then
    echo "ok: typing in the home pie swapped it for the overlay with grouped KRunner results and Enter launched the best match; the home slices worked from the mouse, keyboard, touchpad and touch screen; SummonAnchored opened the home pie as an anchored, hubless fan, and Menu and Activate served a stroke drawn elsewhere; in a nested kwin_wayland with no KWin plugin"
    exit 0
fi
echo "--- app"; grep -v -E 'org.ticktock.input|^ *$' "$home/app.log" | tail -n 30
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
failed=1
exit 1
