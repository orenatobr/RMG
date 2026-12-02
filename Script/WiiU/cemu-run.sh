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

pkill -x Cemu 2>/dev/null || true; sleep 1
"$CEMU" -g "$RPX" >/dev/null 2>&1 &
PID=$!
sleep "$SECS"
if [[ "$PNG" != "/dev/null" ]]; then
    if WID="$("$HELPER" 2>/dev/null)"; then screencapture -x -l "$WID" "$PNG" && echo "window capture: $PNG"; else echo "no Cemu window found, skipping capture"; fi
fi
kill "$PID" 2>/dev/null || true; PID=""; sleep 1
grep -E "$FILTER" "$LOG" | tail -"${LOG_LINES:-40}" || true
