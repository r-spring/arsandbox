#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap NeonRainbow.cpt"
send "worldLabel Neon"
water_profile 0.18 0.04 0.55 0.95 0.24 1.00 1.45 0.990 0.30 0.16 -0.10 0.28
send "crust off"
send "toy off"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.10 0.02 0.18 1.00 0.15 0.80 0.20 0.95 1.00 "rdRegime invert" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 18 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.10 0.55 1.00 0.32 0.08 0.55"
