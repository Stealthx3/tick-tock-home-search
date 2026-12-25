#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Reproduces the race behind the "other" comparison failures of e2e step 12f
# (docs/status/2026-12-24-probe-stall-repro.md). In a headless nested KWin
# with a window titled "Other", the probe asks for "other", and right after
# it starts, KWin is stopped for 300 ms. kglobalaccel runs inside KWin, so
# krunner_keys's shortcut list arrives after its first match. Each delay is
# tried with --no-warm-up (a cold model, as the probe was before
# home-search#127) and without it (the warm-up). The window row comes either
# way; the cold answers lose the two Global Shortcuts rows at some delay, and
# the warmed ones must always have them.
# Usage: probe-stall.sh <ticktock-krunner-probe> <ticktock-home-test-window> [rounds]
# Exit status: 0 when every warmed answer had the rows, 1 when one did not,
# 2 when no answer had them (krunner_keys, from plasma-desktop, missing?).
set -u
PROBE=$(realpath "$1"); TESTWIN=$(realpath "$2"); ROUNDS=${3:-3}
if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"; else home=$(mktemp -d); fi
mkdir -p "$home/config" "$home/runtime" "$home/data" "$home/cache"
chmod 700 "$home/runtime"
cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
pids=""
trap 'kill $pids 2>/dev/null' EXIT
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME 2>/dev/null
kbuildsycoca6 >/dev/null 2>&1
"$TT_TESTWIN" "Other" "$TT_HOME/windows.log" >/dev/null 2>&1 &
pids="$pids $!"
sleep 3
kwin=$(pidof kwin_wayland | cut -d' ' -f1)
for round in $(seq 1 "$TT_ROUNDS"); do
    for delay in none 0.01 0.02 0.03 0.04 0.06 0.08; do
        for mode in cold warm; do
            flag=""; [ "$mode" = cold ] && flag=--no-warm-up
            QT_FORCE_STDERR_LOGGING=1 "$TT_PROBE" $flag other >"$TT_HOME/answer.txt" 2>>"$TT_HOME/probe.err" &
            probe=$!
            if [ "$delay" != none ]; then sleep "$delay"; kill -STOP "$kwin"; sleep 0.3; kill -CONT "$kwin"; fi
            wait "$probe"
            keys=$(awk -F '\t' '$1 == "0" && $5 == "krunner_keys"' "$TT_HOME/answer.txt" | wc -l)
            win=$(awk -F '\t' '$1 == "0" && $5 == "windows"' "$TT_HOME/answer.txt" | wc -l)
            echo "$round $delay $mode keys=$keys windows=$win" >>"$TT_HOME/stall.txt"
        done
    done
done
exit 0
SESSION
chmod +x "$home/session.sh"
group="$home/session.pgid"
trap 'kill -- -"$(cat "$group" 2>/dev/null)" 2>/dev/null; [ -n "${TICKTOCK_TEST_KEEP:-}" ] || rm -rf "$home"' EXIT
trap 'exit 143' INT TERM
TT_HOME="$home" TT_PROBE="$PROBE" TT_TESTWIN="$TESTWIN" TT_ROUNDS="$ROUNDS" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache" XDG_RUNTIME_DIR="$home/runtime" \
KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid sh -c 'echo $$ >"$0"; exec "$@"' "$group" timeout $((60 + ROUNDS * 60)) dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1
cat "$home/stall.txt" 2>/dev/null
echo "--- answers with the two krunner_keys rows, of all answers"
for mode in cold warm; do
    echo "$mode $(grep -c " $mode keys=2" "$home/stall.txt") of $(grep -c " $mode " "$home/stall.txt")"
done
[ "$(grep -c 'keys=2' "$home/stall.txt")" -gt 0 ] || exit 2
[ "$(grep -c ' warm keys=[01] ' "$home/stall.txt")" -eq 0 ]
