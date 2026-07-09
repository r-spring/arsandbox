#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap VolcanicInferno.cpt"
send "worldLabel Lava World"
water_profile 0.95 0.24 0.04 1.00 0.72 0.16 0.95 0.965 0.88 0.40 0.20 0.48
send "crust on"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.00 0.72 0.70 0.58 0.86 1.00 0.50 0.25 0.85 "rdRegime custom 0.018 0.084 0.043 0.064 0.060 0.067" 8 0.035
send "waveBurst 0.9"
send "colorCycle 12 30"
send "useContourLines off"
send "physarumColor 0.10 0.73 1.00 0.22 0.08 0.55"
