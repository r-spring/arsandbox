#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap CoralLagoon.cpt"
send "worldLabel Coral Lagoon"
water_profile 0.00 0.62 0.66 0.95 0.85 0.56 0.85 0.996 0.20 0.12 -0.04 0.11
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
reaction_profile 0.02 0.28 0.30 1.00 0.45 0.50 1.00 0.80 0.45 "rdRegime custom 0.024 0.076 0.055 0.062 0.060 0.066" 9 0.030
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 10 30"
send "useContourLines on"
send "contourLineSpacing 4.0"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
