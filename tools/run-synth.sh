#!/bin/bash
###############################################################################
# Run SARndbox off a fully SYNTHETIC Kinect stream — no physical Kinect, no
# calibration. Renders a planar slope tilted from a 26 cm high left edge down
# to a 0 cm right edge, as a real 30fps stream. The control pipe is enabled
# so you can drive worlds / color animations / fistbump via bin/*.sh scripts
# and pipe commands.
# The synthetic box layout is passed via -slf, so the live calibration file
# etc/BoxLayout.txt is never touched.
#
# Usage:
#   tools/run-synth.sh [seconds] [-- extra SARndbox args]
#   tools/run-synth.sh regen [seconds]     # force-regenerate the stream
#
# Environment:
#   SANDBOX_GPU=nvidia   render via NVIDIA PRIME offload (sets
#                        __NV_PRIME_RENDER_OFFLOAD=1 and
#                        __GLX_VENDOR_LIBRARY_NAME=nvidia); unset = default GPU
#
# Examples:
#   tools/run-synth.sh                 # 60s stream (generated if missing), run
#   tools/run-synth.sh regen 120       # regenerate a 120s stream, then run
#   SANDBOX_GPU=nvidia tools/run-synth.sh   # run on the NVIDIA GPU via PRIME
###############################################################################
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"   # arsandbox-5.1 root
cd "$DIR"
export LD_LIBRARY_PATH=/usr/local/lib:${LD_LIBRARY_PATH:-}

REGEN=0
if [ "${1:-}" = "regen" ]; then REGEN=1; shift; fi
SECS="${1:-60}"; [ $# -ge 1 ] && shift || true

# Scene selection: SYNTH_SCENE=ramp (default; static slope) or abyss
# (whale-vs-kraken game test: shelf/ridge/basin + a channel that digs itself
# open at t=20..30s). Each scene keeps its own stream files.
SCENE="${SYNTH_SCENE:-ramp}"
if [ "$SCENE" = "ramp" ]; then PFX=tools/synth; else PFX="tools/synth-$SCENE"; fi

if [ ! -f "$PFX.depth" ] || [ ! -f "$PFX.color" ] || [ "$REGEN" = "1" ]; then
	echo "Generating ${SECS}s synthetic stream ($PFX.color/.depth, scene=$SCENE)..."
	tools/synth-kinect "$SECS" "$PFX" "$SCENE"
fi

if [ "${SANDBOX_GPU:-}" = "nvidia" ]; then
	export __NV_PRIME_RENDER_OFFLOAD=1
	export __GLX_VENDOR_LIBRARY_NAME=nvidia
	echo "GPU mode: NVIDIA PRIME render offload"
else
	echo "GPU mode: default (set SANDBOX_GPU=nvidia for NVIDIA PRIME offload)"
fi

echo "Launching SARndbox on the synthetic stream (windowed; press Esc to quit, F11 fullscreen)."
echo "Control pipe: bin/pipe.fifo — try:  bin/next-world.sh   or   printf 'colorCycle 1 15\\n' > bin/pipe.fifo"

# Hold the control pipe open for writing for the app's lifetime: a FIFO with
# no writer reads EOF at startup, after which SARndbox's CommandDispatcher
# closes the pipe and never accepts commands again.
[ -p bin/pipe.fifo ] || mkfifo bin/pipe.fifo
sleep 100000 <> bin/pipe.fifo &
PIPE_KEEPALIVE=$!
trap 'kill $PIPE_KEEPALIVE 2>/dev/null' EXIT

./bin/SARndbox -f "$PFX" -uhm -slf "$DIR/$PFX-boxlayout.txt" -cp bin/pipe.fifo "$@"
