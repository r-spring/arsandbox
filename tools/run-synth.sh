#!/bin/bash
###############################################################################
# Run SARndbox off a fully SYNTHETIC Kinect stream — no physical Kinect, no
# calibration. Renders a central hill that declines to 0 elevation at the box
# edges, as a real 30fps stream. The control pipe is enabled so you can drive
# worlds / color animations / fistbump via bin/*.sh scripts and pipe commands.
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

if [ ! -f tools/synth.depth ] || [ ! -f tools/synth.color ] || [ "$REGEN" = "1" ]; then
	echo "Generating ${SECS}s synthetic stream (tools/synth.color/.depth)..."
	tools/synth-kinect "$SECS" tools/synth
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
exec ./bin/SARndbox -f tools/synth -uhm -slf "$DIR/tools/synth-boxlayout.txt" -cp bin/pipe.fifo "$@"
