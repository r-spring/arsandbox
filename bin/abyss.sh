#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap Abyss.cpt"
send "worldLabel The Abyss"
water_profile 0.00 0.02 0.08 0.10 0.12 0.24 0.35 0.968 0.24 0.62 -0.03 0.08
send "crust off"
send "toy off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.08 0.04 0.16 0.75 0.65 1.00 0.55 0.80 1.00 "rdRegime custom 0.008 0.092 0.026 0.065 0.040 0.071" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 5 30"
send "useContourLines on"
send "contourLineSpacing 10.0"
send "physarumColor 1.00 0.10 0.62 0.55 0.28 0.08"
