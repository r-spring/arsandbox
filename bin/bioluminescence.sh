#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap Bioluminescence.cpt"
send "worldLabel Bioluminescence"
water_profile 0.00 0.05 0.12 0.00 0.95 0.82 0.90 0.988 0.28 0.34 -0.05 0.07
send "crust off"
send "toy off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.02 0.06 0.12 0.10 1.00 0.95 1.00 0.30 0.85 "rdRegime custom 0.020 0.080 0.046 0.062 0.062 0.061" 12 0.025
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 14 30"
send "useContourLines on"
send "contourLineSpacing 6.0"
send "physarumColor 1.00 0.10 0.55 0.55 0.32 0.08"
