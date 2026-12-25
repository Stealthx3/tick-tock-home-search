#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The first search after a login. tick-tock-home loads KRunner's plugins
# shortly after its start, while nobody waits, all but KDE's unit converter:
# that one asks the internet for currency rates when it loads, so it comes
# with the first search that has something to convert, a number and a unit's
# first letter (SearchController::prepare()).
# In a headless nested KWin, each time with a fresh app:
#   - the plugins are there before any search, the converter is not;
#   - every key typed into the first search reaches it, and the open pie
#     never loses the keyboard (the activity manager starts before it opens);
#   - a search for an app, and a sum, find it and leave the converter out;
#   - "3 km in miles" and "5 usd in eur", typed as the very first search, and
#     the latter handed over whole (Search on D-Bus), give their answers.
# The saved currency rates are the test's own and new, so nothing here needs
# or asks the internet. Where the converter is not installed (the CI images),
# its answers are not looked for, which is said; a sum stands in for them.
#
# Usage: test-first-search.sh <tick-tock-home> <qml import path> <matrix>
#          <fake input> <no-core library>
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
mkdir -p "$home/config" "$home/runtime" "$home/cache" "$home/data/applications" "$home/data/libkunitconversion"
chmod 700 "$home/runtime"
cat >"$home/data/applications/tt-lantern.desktop" <<'E2'
[Desktop Entry]
Type=Application
Name=Lantern
Exec=true
Icon=application-x-executable
Categories=Utility;
E2
# The bank's format: one euro is this many dollars.
cat >"$home/data/libkunitconversion/currency.xml" <<'E2'
<?xml version="1.0" encoding="UTF-8"?>
<Envelope><Cube><Cube time="2026-12-16"><Cube currency="USD" rate="1.25"/></Cube></Cube></Envelope>
E2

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
kbuildsycoca6 >/dev/null 2>&1
call() { dbus-send --session --print-reply --dest=org.ticktock.Home /Home "org.ticktock.Home.$@" >/dev/null 2>&1; }
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.Home /Home org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.Home "string:$1" 2>/dev/null
}
results() { prop Results; }
# has <plugin>: KRunner says that it loaded it.
has() { grep -q "Loaded: \"$1\"" "$log" && echo yes || echo no; }
# start <name>: a fresh app, until its search is ready.
start() {
    log="$h/app-$1.log"
    LD_PRELOAD="$TT_NOCORE" QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" TICKTOCK_HOME_DRY_RUN=1 QT_FORCE_STDERR_LOGGING=1 \
        QT_LOGGING_RULES="kf.runner.debug=true" \
        "$TT_APP" >"$log" 2>&1 &
    pid=$!
    for _ in $(seq 1 120); do grep -q 'the search is ready in' "$log" && break; sleep 0.25; done
    sleep 0.5
}
stop() { kill "$pid"; wait "$pid" 2>/dev/null; }
# answer <name> <pattern>: whether a result with it comes within 10 s.
answer() {
    found=no
    for _ in $(seq 1 40); do results | grep -q "$2" && { found=yes; break; }; sleep 0.25; done
    results >"$h/results-$1.txt"
    echo "$1=$found" >>"$r"
}
open() { call SummonAt int32:640 int32:400; sleep 1; }

start letters
echo "ready=$(grep -c 'the search is ready in' "$log"),$(has krunner_services),$(has unitconverter)" >>"$r"
open
# shellcheck disable=SC2086
"$TT_FAKE" type lantern sleep 300
answer letters Lantern
# Every key reached the field: a lost one can still find the app ("ltern").
echo "letters_query=$(prop Query | sed 's/^ *variant *//')" >>"$r"
echo "letters_kept=$(grep -q 'the open pie lost the keyboard' "$log" && echo no || echo yes)" >>"$r"
echo "letters_converter=$(has unitconverter)" >>"$r"
"$TT_FAKE" key 1 sleep 400 key 1 sleep 400
open
"$TT_FAKE" type 5+6 sleep 300
answer sum 11
echo "sum_converter=$(has unitconverter)" >>"$r"
stop

# As typed: 57 is the space bar.
start length
open
"$TT_FAKE" type 3 key 57 type km key 57 type in key 57 type miles sleep 300
answer length '1\.86'
echo "units_converter=$(has unitconverter)" >>"$r"
stop
start money
open
"$TT_FAKE" type 5 key 57 type usd key 57 type in key 57 type eur sleep 300
answer money '4\.00'
stop
start whole
call Search 'string:5 usd in eur' int32:640 int32:400
answer whole '4\.00'
stop
echo "ended=1" >>"$r"
SESSION
chmod +x "$home/session.sh"

TT_HOME="$home" TT_APP="$1" TT_QMLPATH="$2" TT_MATRIX="$3" TT_FAKE="$4" TT_NOCORE="$5" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
XDG_CURRENT_DESKTOP=KDE KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 180 dbus-run-session -- kwin_wayland --virtual \
    --width 1280 --height 800 --no-lockscreen --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1

r="$home/result"
cat "$r" 2>/dev/null
failed=0
check() { grep -qx "$1" "$r" 2>/dev/null || { echo "FAIL: $2"; failed=1; }; }
check 'ended=1' "the session did not come to its end"
check 'ready=1,yes,no' "before any search KRunner's plugins are not loaded, or the unit converter is"
check 'letters=yes' "the first search did not find the app"
check 'letters_query=lantern' "keys typed into the first search were lost"
check 'letters_kept=yes' "the open pie lost the keyboard during the first search"
check 'letters_converter=no' "a search for an app loaded the unit converter"
check 'sum=yes' "5+6 did not give the sum"
check 'sum_converter=no' "a sum loaded the unit converter"
if grep -qx 'units_converter=yes' "$r"; then
    check 'length=yes' "\"3 km in miles\" as the first search gave no answer"
    check 'money=yes' "\"5 usd in eur\" as the first search gave no answer"
    check 'whole=yes' "\"5 usd in eur\" handed over whole gave no answer"
elif find /usr -name unitconverter.so -path '*krunner*' 2>/dev/null | grep -q .; then
    echo "FAIL: \"3 km in miles\" did not load the unit converter"; failed=1
else
    echo "note: KDE's unit converter is not installed here; its answers were not looked for"
fi
[ "$failed" = 0 ] && echo "PASS" || { tail -20 "$home"/app-*.log "$home"/results-* 2>/dev/null; exit 1; }
