#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap HeightColorMap.cpt"
send "worldLabel Default"
water_profile 0.00 0.22 0.95 0.82 0.92 1.00 1.00 0.9921875 0.35 0.18 -0.05 0.20
send "crust off"
send "toy off"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.10 0.14 0.30 1.00 0.95 0.85 0.40 0.85 1.00 "rdRegime custom 0.012 0.088 0.044 0.064 0.062 0.067" 6 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 8 30"
send "useContourLines on"
send "contourLineSpacing 0.75"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
