#!/usr/bin/env bash
# Runs a .rpx in Cemu (macOS), waits, captures ONLY the Cemu window, prints OSReport lines, then quits Cemu.
# Serialized with a lock so several agents or shells never kill each other's Cemu instance.
# usage: cemu-run.sh <file.rpx> <seconds> <out.png|/dev/null> [log-filter-regex]
# env:   LOG_LINES (default 40), CEMU_BIN, SHOT_EVERY (also capture every N seconds to <out>-<second>.png)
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
cleanup() { [[ -n "$PID" ]] && kill "$PID" 2>/dev/null || true; [[ -n "${UDP_PID:-}" ]] && kill "$UDP_PID" 2>/dev/null || true; rmdir "$LOCK" 2>/dev/null || true; }
trap cleanup EXIT

# Never kill a Cemu that someone else started: wait (up to 20 minutes) until none is running.
# touch keeps the lock fresh so another runner never treats it as stale while we wait.
for _ in $(seq 1 600); do pgrep -x Cemu >/dev/null || break; touch "$LOCK"; sleep 2; done
if pgrep -x Cemu >/dev/null; then echo "Cemu is still running (not started by this script), giving up" >&2; exit 1; fi
SD_LOG_DIR="$HOME/Library/Application Support/Cemu/sdcard/rmg/logs"
SD_LOG="$SD_LOG_DIR/last.log"
mkdir -p "$SD_LOG_DIR"; rm -f "$SD_LOG"   # apps mirror OSReport here when the directory exists (osal/log_wrap.c)
# Out of band log: apps send every OSReport line over UDP to 127.0.0.1:47651 (osal/log_wrap.c).
UDP_LOG=/tmp/rmg-udp.log
rm -f "$UDP_LOG"
python3 - "$UDP_LOG" "$((SECS + 20))" <<'PYEOF' &
import socket, sys, time
path, seconds = sys.argv[1], float(sys.argv[2])
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("127.0.0.1", 47651))
sock.settimeout(1.0)
end = time.time() + seconds
with open(path, "ab", buffering=0) as out:
    while time.time() < end:
        try:
            data, _ = sock.recvfrom(4096)
        except socket.timeout:
            continue
        out.write(data)
PYEOF
UDP_PID=$!
"$CEMU" -g "$RPX" >/dev/null 2>&1 &
PID=$!
DEATH_LOG=/tmp/rmg-cemu-death.log
OURS=/tmp/rmg-cemu-ours.log
MODULE="$(basename "$RPX" .rpx)"
rm -f "$DEATH_LOG" "$OURS"
for ((i = 0; i < SECS; i++)); do
    sleep 1
    # Keep a private copy of the Cemu log while it still belongs to our run: another Cemu truncates the shared
    # file, which would otherwise lose everything, including crash traces.
    if grep -q "Loaded module '$MODULE'" "$LOG" 2>/dev/null; then cp "$LOG" "$OURS" 2>/dev/null || true; fi
    if ! kill -0 "$PID" 2>/dev/null; then
        # Snapshot the shared Cemu log right away, before another Cemu truncates it, so a crash trace survives.
        cp "$LOG" "$DEATH_LOG" 2>/dev/null || true
        echo "NOTE: Cemu exited after ${i}s, before the run ended (crash or killed by another session), result is partial" >&2
        grep -iE "crash|exception|signal|unhandled|trace|abort|Unsupported vertex" "$DEATH_LOG" 2>/dev/null | tail -8 >&2 || true
        break
    fi
    if [[ -n "${SHOT_EVERY:-}" && "$PNG" != "/dev/null" ]] && (((i + 1) % SHOT_EVERY == 0)); then
        STEP_WID="$("$HELPER" "$PID" 2>/dev/null)" && screencapture -x -l "$STEP_WID" "${PNG%.png}-$((i + 1)).png" || true
    fi
done
if [[ "$PNG" != "/dev/null" ]]; then
    WID=""
# The window can appear late or be briefly off screen: retry for a few seconds, never fall back to another process.
for _ in 1 2 3 4 5 6; do WID="$("$HELPER" "$PID" 2>/dev/null)" && break; WID=""; sleep 1; done
    if [[ -n "$WID" ]]; then screencapture -x -l "$WID" "$PNG" && echo "window capture: $PNG"; else echo "no window for our Cemu process, skipping capture"; fi
fi
kill "$PID" 2>/dev/null || true; PID=""; sleep 1
# The shared Cemu log is truncated by any other Cemu that starts meanwhile, so prefer our own SD log.
if [[ -s "$UDP_LOG" ]]; then
    # The UDP log is complete and ordered, and no other session can overwrite it.
    grep -E "$FILTER" "$UDP_LOG" | tail -"${LOG_LINES:-40}" || true
elif [[ -s "$OURS" ]]; then
    # The sampled Cemu log is the most complete (it also holds Cemu's own messages and crash traces).
    grep -E "$FILTER" "$OURS" | tail -"${LOG_LINES:-40}" || true
elif [[ -s "$SD_LOG" ]]; then
    if ! grep -q "Loaded module '$MODULE'" "$LOG" 2>/dev/null; then
        echo "NOTE: Cemu log.txt was overwritten by another session, showing the SD log of this run" >&2
    fi
    sed 's/^/[OSConsole] /' "$SD_LOG" | grep -E "$FILTER" | tail -"${LOG_LINES:-40}" || true
else
    grep -E "$FILTER" "$LOG" | tail -"${LOG_LINES:-40}" || true
fi
