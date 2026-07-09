#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap InvertedNeon.cpt"
send "worldLabel Inverted Neon"
water_profile 0.02 0.00 0.08 0.95 0.05 0.55 1.40 0.988 0.34 0.24 0.12 0.24
send "crust off"
send "physarum off"
send "abyss off"
send "rd on"
# Pin an explicit baseline regime before inverting so the inverted look is the
# same no matter which world ran before (invert swaps the CURRENT feed/kill):
reaction_profile 1.00 0.94 0.08 0.08 0.28 1.00 0.12 0.95 0.22 "rdRegime custom 0.012 0.088 0.044 0.064 0.062 0.067" 8 0.035
send "rdRegime invert"
send "colorCycle 16 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 1.00 0.55 0.10 0.32 0.55 0.08"
