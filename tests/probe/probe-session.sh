#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The KRunner check-first experiment (docs/status.md): in a headless nested
# KWin, one test app ("Tidewatch", installed as a desktop file) has an open
# window titled "Tide tables", and KRunner's ResultsModel is asked for
# "tide", "tidewatch", "2+3" and "sett". Prints the probe's output.
# Usage: probe-session.sh <ticktock-krunner-probe> <ticktock-home-test-window>
set -u
PROBE=$(realpath "$1"); TESTWIN=$(realpath "$2")
if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"; else home=$(mktemp -d); fi
mkdir -p "$home/config" "$home/runtime" "$home/data/applications" "$home/cache"
chmod 700 "$home/runtime"
cat >"$home/data/applications/org.ticktock.Tidewatch.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Tidewatch
GenericName=Tide table viewer
Exec=$TESTWIN "Tide tables" $home/windows.log org.ticktock.Tidewatch
Icon=weather-clear
Categories=Utility;
# KWin 6.8.3 crashes in a headless session when a window of an app with
# startup notification asks for an activation token (docs/status.md).
StartupNotify=false
DESKTOP
cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
# What this script starts, by pid: `kill $(jobs -p)` kills nothing in dash
# (the Dell's and Debian's /bin/sh), where $(...) runs without the jobs.
pids=""
trap 'kill $pids 2>/dev/null' EXIT
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME 2>/dev/null
kbuildsycoca6 >/dev/null 2>&1
"$TT_TESTWIN" "Tide tables" "$TT_HOME/windows.log" org.ticktock.Tidewatch >/dev/null 2>&1 &
pids="$pids $!"
sleep 2
"$TT_PROBE" tide tidewatch "2+3" sett term >"$TT_HOME/probe.out" 2>"$TT_HOME/probe.err"
"$TT_PROBE" --single krunner_services tide >>"$TT_HOME/probe.out" 2>>"$TT_HOME/probe.err"
# Which app owns the window: KWin's getWindowInfo names its desktop file.
uuid=$(grep -o 'windows_0_{[^}]*}' "$TT_HOME/probe.out" | head -n 1 | sed 's/windows_0_//')
echo "windowinfo $uuid" >>"$TT_HOME/probe.out"
dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.getWindowInfo "string:$uuid" 2>&1 \
    | grep -A1 -E '"(desktopFile|resourceClass|caption)"' | tr -s ' \n' ' ' >>"$TT_HOME/probe.out"
echo >>"$TT_HOME/probe.out"
exit 0
SESSION
chmod +x "$home/session.sh"
# The nested session in a process group of its own, killed whole at the end:
# whatever outlives its bus (a timeout, a helper) goes with it.
group="$home/session.pgid"
trap 'kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null; [ -n "${TICKTOCK_TEST_KEEP:-}" ] || rm -rf "$home"' EXIT
trap 'exit 143' INT TERM # the EXIT trap then runs too
TT_HOME="$home" TT_PROBE="$PROBE" TT_TESTWIN="$TESTWIN" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout 90 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1; echo "kwin exit=$?"
cat "$home/probe.out"; echo "--- stderr"; tail -n 30 "$home/probe.err"; echo "--- kwin"; tail -n 15 "$home/kwin.log"
