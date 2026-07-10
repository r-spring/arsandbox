#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap KelpForest.cpt"
send "worldLabel Kelp Forest"
water_profile 0.03 0.20 0.18 0.46 0.56 0.28 0.55 0.986 0.42 0.30 -0.08 0.16
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
reaction_profile 0.04 0.22 0.10 1.00 0.75 0.30 0.55 0.95 0.70 "rdRegime custom 0.016 0.086 0.039 0.064 0.050 0.068" 8 0.040
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 7 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.10 0.79 1.00 0.19 0.08 0.55"
