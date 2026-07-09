#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap VolcanicInferno.cpt"
send "worldLabel Volcanic Inferno"
water_profile 0.92 0.16 0.02 1.00 0.40 0.05 1.30 0.955 0.82 0.36 0.26 0.65
send "crust on"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.05 0.78 0.88 0.72 0.90 1.00 0.20 0.88 0.18 "rdRegime custom 0.019 0.083 0.045 0.063 0.062 0.067" 8 0.035
send "waveBurst 1.2"
send "colorCycle 13 30"
send "useContourLines off"
send "physarumColor 0.10 0.73 1.00 0.22 0.08 0.55"
