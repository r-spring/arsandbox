#!/bin/bash
###############################################################################
# Desktop launcher for the AR Sandbox synthetic-depth demo.
# Starts SARndbox on the synthetic "abyss" scene (no Kinect needed): a shelf,
# a sand ridge, and a deep basin where the whale-vs-kraken game plays out —
# the channel digs itself open ~20s in. After startup it switches to the
# Bioluminescence world (the festival showpiece palette).
#
# Esc quits, F11 toggles fullscreen. Keyboard while the window is focused:
#   1/2 = rain/drain water   3/4 = previous/next world
#   5/6 = color cycle slower/faster   7 = wave burst (sonar ping)
#   8/9 = spawn whale/kraken   0 = reset the abyss game
###############################################################################
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$DIR"

# Session fallbacks (usually inherited from the desktop session already):
export DISPLAY="${DISPLAY:-:0}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
if [ -z "${XAUTHORITY:-}" ]; then
	XA="$(ls "$XDG_RUNTIME_DIR"/.mutter-Xwaylandauth.* 2>/dev/null | head -1)"
	[ -n "$XA" ] && export XAUTHORITY="$XA"
fi

# Launch on the abyss game scene (10-minute stream, generated on first use)
# and LOOP: when the stream ends the app exits and is relaunched fresh, so
# the demo stays up until you quit it. A quick exit (under 60s — Esc pressed
# or a startup failure) ends the loop instead of fighting you.
while :; do
	LOOP_START=$SECONDS
	SYNTH_SCENE=abyss tools/run-synth.sh 600 &
	SANDBOX_PID=$!

	# Give the app time to open its window and the control pipe, then enter
	# the Bioluminescence showpiece world:
	sleep 10
	bin/bioluminescence.sh >/dev/null 2>&1 || true

	# Drain the water sim's startup slosh (the terrain "morphing in" during
	# the first second makes the solver slosh transiently): pull water out
	# hard for a few seconds, then return the global rate to zero. Removes
	# water only — nothing is ever added automatically.
	printf 'addWater -3\n' > bin/pipe.fifo 2>/dev/null || true
	sleep 12
	printf 'addWater 3\n' > bin/pipe.fifo 2>/dev/null || true

	wait $SANDBOX_PID || true
	if [ $((SECONDS-LOOP_START)) -lt 60 ]; then
		break
	fi
done
