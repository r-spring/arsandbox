#!/usr/bin/env bash
# Four-state reaction-diffusion cycle: on -> invert -> random -> off.
# Shared by the arcade daemon and the in-window Vrui key 0; state in
# /tmp/arsandbox-reaction-state. World scripts also switch rd on/off
# underneath; each press just applies its state.
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIPE="$DIR/pipe.fifo"
STATE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-reaction-state"
[ -p "$PIPE" ] || exit 0
# pipe_send: write stdin to the FIFO, but never hang if the app is down
# (an unread FIFO blocks writers forever; timeout covers that).
pipe_send() { timeout 2 bash -c 'cat > "$1"' _ "$PIPE" || echo "$(basename "$0"): pipe write timed out — is SARndbox running?" >&2; }


S=0
[ -f "$STATE" ] && S="$(cat "$STATE" 2>/dev/null)"
case "$S" in ''|*[!0-9]*) S=0 ;; esac
S=$(( (S + 1) % 4 ))
echo "$S" > "$STATE"

case "$S" in
	1) printf 'rd on\n'              | pipe_send; echo "reaction-cycle: on" ;;
	2) printf 'rdInvert\n'           | pipe_send; echo "reaction-cycle: invert" ;;
	3) printf 'rdRestart 10 0.03\n'  | pipe_send; echo "reaction-cycle: random" ;;
	0) printf 'rd off\nrdClear\n'    | pipe_send; echo "reaction-cycle: off" ;;
esac
