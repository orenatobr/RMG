#!/usr/bin/env bash
# Runs a .rpx in Cemu (macOS), waits, captures ONLY the Cemu window, prints the OSReport lines, then quits Cemu.
# usage: cemu-run.sh <file.rpx> <seconds> <out.png> [log-filter-regex]
set -euo pipefail
RPX="${1:?rpx}"; SECS="${2:-15}"; PNG="${3:-/tmp/cemu.png}"; FILTER="${4:-OSConsole}"
CEMU="${CEMU_BIN:-/Applications/Cemu.app/Contents/MacOS/Cemu}"
LOG="$HOME/Library/Application Support/Cemu/log.txt"
HELPER="${CEMU_WINDOW_ID_BIN:-}"
pkill -x Cemu 2>/dev/null || true; sleep 1
"$CEMU" -g "$RPX" >/dev/null 2>&1 &
PID=$!
sleep "$SECS"
if [[ -n "$HELPER" ]] && WID="$("$HELPER" 2>/dev/null)"; then screencapture -x -l "$WID" "$PNG" && echo "window capture: $PNG"; else echo "no window id helper, skipping capture"; fi
kill "$PID" 2>/dev/null || true; sleep 1
grep -E "$FILTER" "$LOG" | tail -${LOG_LINES:-40}
