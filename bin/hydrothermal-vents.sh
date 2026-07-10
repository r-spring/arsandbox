#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap HydrothermalVents.cpt"
send "worldLabel Hydrothermal Vents"
water_profile 0.08 0.30 0.32 0.92 0.44 0.10 0.80 0.972 0.58 0.42 -0.14 0.18
send "crust on"
send "toy off"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.10 0.06 0.03 1.00 0.45 0.10 1.00 0.92 0.75 "rdRegime custom 0.017 0.085 0.044 0.063 0.061 0.067" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 11 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.10 0.93 1.00 0.12 0.08 0.55"
