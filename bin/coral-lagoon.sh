#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap CoralLagoon.cpt"
send "worldLabel Coral Lagoon"
water_profile 0.00 0.62 0.66 0.95 0.85 0.56 0.85 0.996 0.20 0.12 0.04 0.22
send "crust off"
send "physarum on"
send "abyss off"
send "rd on"
reaction_profile 0.22 0.18 0.62 1.00 0.95 0.28 0.95 0.18 0.72 "rdRegime custom 0.018 0.082 0.041 0.063 0.058 0.066" 9 0.030
send "colorCycle 10 30"
send "useContourLines on"
send "contourLineSpacing 4.0"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
