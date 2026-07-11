#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap InvertedNeon.cpt"
send "worldLabel Inverted Neon"
water_profile 0.24 0.00 0.51 1.00 0.94 0.35 1.40 0.988 0.34 0.24 -0.12 0.12
send "crust off"
send "toy off"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.05 0.10 0.35 0.25 0.55 1.00 1.00 0.95 0.30 "rdRegime invert" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 16 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 1.00 0.55 0.10 0.32 0.55 0.08"
