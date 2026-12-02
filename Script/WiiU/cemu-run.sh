#!/usr/bin/env bash
# Runs a .rpx in Cemu (macOS), waits, captures ONLY the Cemu window, prints OSReport lines, then quits Cemu.
# Serialized with a lock so several agents or shells never kill each other's Cemu instance.
# usage: cemu-run.sh <file.rpx> <seconds> <out.png|/dev/null> [log-filter-regex]
# env:   LOG_LINES (default 40), CEMU_BIN
set -euo pipefail
RPX="${1:?rpx}"; SECS="${2:-15}"; PNG="${3:-/tmp/cemu.png}"; FILTER="${4:-OSConsole}"
CEMU="${CEMU_BIN:-/Applications/Cemu.app/Contents/MacOS/Cemu}"
LOG="$HOME/Library/Application Support/Cemu/log.txt"
HERE="$(cd "$(dirname "$0")" && pwd)"
HELPER=/tmp/rmg-cemu-window-id
LOCK=/tmp/rmg-cemu.lock

[[ -x "$HELPER" && "$HELPER" -nt "$HERE/cemu_window_id.swift" ]] || swiftc -O "$HERE/cemu_window_id.swift" -o "$HELPER"

# Take the lock; steal it if it is older than 15 minutes (a crashed run).
until mkdir "$LOCK" 2>/dev/null; do
    if [[ -n "$(find "$LOCK" -maxdepth 0 -mmin +15 2>/dev/null)" ]]; then rmdir "$LOCK" 2>/dev/null || true; fi
    sleep 2
done
PID=""
cleanup() { [[ -n "$PID" ]] && kill "$PID" 2>/dev/null || true; rmdir "$LOCK" 2>/dev/null || true; }
trap cleanup EXIT

# Never kill a Cemu that someone else started: wait (up to 20 minutes) until none is running.
# touch keeps the lock fresh so another runner never treats it as stale while we wait.
for _ in $(seq 1 600); do pgrep -x Cemu >/dev/null || break; touch "$LOCK"; sleep 2; done
if pgrep -x Cemu >/dev/null; then echo "Cemu is still running (not started by this script), giving up" >&2; exit 1; fi
"$CEMU" -g "$RPX" >/dev/null 2>&1 &
PID=$!
sleep "$SECS"
if [[ "$PNG" != "/dev/null" ]]; then
    WID=""
# The window can appear late or be briefly off screen: retry for a few seconds, never fall back to another process.
for _ in 1 2 3 4 5 6; do WID="$("$HELPER" "$PID" 2>/dev/null)" && break; WID=""; sleep 1; done
    if [[ -n "$WID" ]]; then screencapture -x -l "$WID" "$PNG" && echo "window capture: $PNG"; else echo "no window for our Cemu process, skipping capture"; fi
fi
kill "$PID" 2>/dev/null || true; PID=""; sleep 1
grep -E "$FILTER" "$LOG" | tail -"${LOG_LINES:-40}" || true
