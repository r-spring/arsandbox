#!/usr/bin/env bash
###############################################################################
# launch-exhibit.sh — one-click production launcher for the AR Sandbox.
#
# Started from the desktop shortcut (~/Desktop/AR-Sandbox.desktop) or a shell.
# Brings up the full exhibit stack with all the settled production settings:
#   * SARndbox with -uhm (height map) and NO -uhs — the exhibit runs shadeless
#     at full brightness by owner decision (2026-07-10).
#   * The arcade button/joystick daemon (bin/arcade-buttons.py).
#   * The resting world (coral lagoon) once the control pipe answers.
# Safe to click twice: if a SARndbox already owns the control pipe, it will
# not start a second instance (two instances fight over the Kinect and pipe).
###############################################################################
set -u
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$DIR"

export LD_LIBRARY_PATH=/usr/local/lib:${LD_LIBRARY_PATH:-}
export DISPLAY="${DISPLAY:-:0}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
if [ -z "${XAUTHORITY:-}" ]; then
	XAUTHORITY="$(ls "$XDG_RUNTIME_DIR"/.mutter-Xwaylandauth.* 2>/dev/null | head -1)"
	[ -n "$XAUTHORITY" ] && export XAUTHORITY
fi

LOG=/tmp/arsandbox-exhibit.log
say() { echo "$(date '+%H:%M:%S') $*" >> "$LOG"; }
say "=== launch-exhibit invoked ==="

# --- single-instance guard (pipe ownership is the source of truth) ----------
if [ -p bin/pipe.fifo ] && [ -n "$(lsof -t bin/pipe.fifo 2>/dev/null)" ]; then
	say "SARndbox already owns bin/pipe.fifo — not starting a second instance"
	command -v zenity >/dev/null && zenity --info --timeout 5 \
		--text="AR Sandbox is already running." 2>/dev/null
	exit 0
fi

# --- button/joystick daemon (idempotent) -------------------------------------
if ! pgrep -f "python3 .*arcade-buttons\.py" >/dev/null; then
	say "starting arcade-buttons daemon"
	nohup python3 bin/arcade-buttons.py >> /tmp/arcade-daemon.log 2>&1 &
fi

# --- the app -----------------------------------------------------------------
say "starting SARndbox (-uhm, no shading, control pipe on)"
nohup ./bin/SARndbox -uhm -cp bin/pipe.fifo >> /tmp/sarndbox-app.log 2>&1 &

# --- wait for the control pipe, then set the resting world -------------------
for _ in $(seq 1 30); do
	sleep 1
	[ -n "$(lsof -t bin/pipe.fifo 2>/dev/null)" ] && break
done
if [ -z "$(lsof -t bin/pipe.fifo 2>/dev/null)" ]; then
	say "ERROR: app never opened the control pipe (see /tmp/sarndbox-app.log)"
	command -v zenity >/dev/null && zenity --error --timeout 10 \
		--text="AR Sandbox failed to start — check the Kinect connection." 2>/dev/null
	exit 1
fi
sleep 2
echo "3" > "/tmp/arsandbox-$(basename "$DIR")-current-world"
bin/coral-lagoon.sh >> "$LOG" 2>&1 || true
say "exhibit up — resting world: coral lagoon"
exit 0
