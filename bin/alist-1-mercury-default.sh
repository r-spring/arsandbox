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
# Sourced, so its commands and these share one pipe write (world-lib.sh).
. "$(dirname "${BASH_SOURCE[0]}")/default-world.sh"

send "toy on"
send "toyLoad MercuryFlow"
send "toyOpacity 0.85"
send "toyBlend screen"
send "toyChannel 0 noise"
send "toyChannel 1 bathymetry"
send "toyChannel 2 water"
send "toyChannel 3 previous"
send "physarumSense 0"
send "rdGraze 0"
send "rdTrailFeed 0"
# "Neither" world (policy 2026-07-10): no slime, no reaction — undo the
# RD that the sourced default-world.sh switches on.
send "physarum off"
send "rd off"
send "rdClear"
echo "A-list #1 'Liquid Mercury' applied (default world + MercuryFlow 0.85 screen)."
