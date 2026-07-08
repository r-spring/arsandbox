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
reaction_profile 1.00 0.94 0.08 0.08 0.28 1.00 0.12 0.95 0.22 "rdRegime invert" 8 0.035
send "colorCycle 16 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
