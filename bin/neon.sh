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
reaction_profile 0.55 1.00 0.12 1.00 0.10 0.86 0.00 0.86 1.00 "rdRegime invert" 8 0.035
send "colorCycle 18 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
