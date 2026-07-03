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
DIR="$HOME/src/arsandbox-5.1"
cd "$DIR"

# Session fallbacks (usually inherited from the desktop session already):
export DISPLAY="${DISPLAY:-:0}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
if [ -z "${XAUTHORITY:-}" ]; then
	XA="$(ls "$XDG_RUNTIME_DIR"/.mutter-Xwaylandauth.* 2>/dev/null | head -1)"
	[ -n "$XA" ] && export XAUTHORITY="$XA"
fi

# Launch on the abyss game scene (5-minute stream, generated on first use):
SYNTH_SCENE=abyss tools/run-synth.sh 300 &
SANDBOX_PID=$!

# Give the app time to open its window and the control pipe, then enter the
# Bioluminescence showpiece world:
sleep 10
bin/bioluminescence.sh >/dev/null 2>&1 || true

wait $SANDBOX_PID
