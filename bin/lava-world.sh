#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap VolcanicInferno.cpt"
send "worldLabel Lava World"
water_profile 0.43 0.00 0.00 0.35 0.83 1.00 0.95 0.965 0.88 0.40 -0.20 0.24
send "crust on"
send "toy off"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.08 0.05 0.04 1.00 0.50 0.05 1.00 0.85 0.40 "rdRegime custom 0.018 0.084 0.043 0.064 0.060 0.067" 8 0.035
send "waveBurst 0.9"
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 12 30"
send "useContourLines off"
send "physarumColor 0.10 0.73 1.00 0.22 0.08 0.55"
