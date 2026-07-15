#!/usr/bin/env bash
###############################################################################
# A-LIST #1 — "Liquid Mercury"  (user-certified 2026-07-09 22:33)
#
# Default world + MercuryFlow feedback toy, 0.85 screen blend.
# Reference capture: .ultra/shadertoy-showpieces/shots/alist-1-capture.png
# (main repo). Note: the look blooms with standing water in the box — pour
# generously (or hold the water button); the toy's glowing wakes follow the
# real simulated currents. Ecosystem off for a clean liquid read.
###############################################################################
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

bash "$SCRIPT_DIR/default-world.sh"
sleep 1

PIPE="$SCRIPT_DIR/pipe.fifo"
{
	printf 'toy on\n'
	printf 'toyLoad MercuryFlow\n'
	printf 'toyOpacity 0.85\n'
	printf 'toyBlend screen\n'
	printf 'toyChannel 0 noise\n'
	printf 'toyChannel 1 bathymetry\n'
	printf 'toyChannel 2 water\n'
	printf 'toyChannel 3 previous\n'
	printf 'physarumSense 0\n'
	printf 'rdGraze 0\n'
	printf 'rdTrailFeed 0\n'
	# "Neither" world (policy 2026-07-10): no slime, no reaction — undo the
	# RD that the chained default-world.sh switches on.
	printf 'physarum off\n'
	printf 'rd off\n'
	printf 'rdClear\n'
} > "$PIPE"
echo "A-list #1 'Liquid Mercury' applied (default world + MercuryFlow 0.85 screen)."
