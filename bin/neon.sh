#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap NeonRainbow.cpt"
send "worldLabel Neon"
water_profile 0.18 0.04 0.55 0.95 0.24 1.00 1.45 0.990 0.30 0.16 0.10 0.28
send "crust off"
send "physarum off"
send "abyss off"
send "rd on"
# Pin an explicit baseline regime before inverting so the inverted look is the
# same no matter which world ran before (invert swaps the CURRENT feed/kill):
reaction_profile 0.55 1.00 0.12 1.00 0.10 0.86 0.00 0.86 1.00 "rdRegime custom 0.012 0.088 0.044 0.064 0.062 0.067" 8 0.035
send "rdRegime invert"
send "colorCycle 18 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.10 0.55 1.00 0.32 0.08 0.55"
