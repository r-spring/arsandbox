#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap Bioluminescence.cpt"
send "worldLabel Bioluminescence"
water_profile 0.00 0.05 0.12 0.00 0.95 0.82 0.90 0.988 0.28 0.34 0.05 0.14
send "crust off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 1.00 0.38 0.26 0.05 0.42 1.00 0.78 1.00 0.72 "rdRegime custom 0.020 0.080 0.046 0.062 0.064 0.066" 12 0.025
send "colorCycle 14 30"
send "useContourLines on"
send "contourLineSpacing 6.0"
send "physarumColor 1.00 0.10 0.55 0.55 0.32 0.08"
