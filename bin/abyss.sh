#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap Abyss.cpt"
send "worldLabel The Abyss"
water_profile 0.00 0.02 0.08 0.10 0.12 0.24 0.35 0.968 0.24 0.62 0.03 0.08
send "crust off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.95 0.55 0.12 0.10 0.28 0.88 0.50 0.24 0.78 "rdRegime custom 0.008 0.092 0.030 0.067 0.045 0.071" 8 0.035
send "colorCycle 5 30"
send "useContourLines on"
send "contourLineSpacing 10.0"
send "physarumColor 1.00 0.10 0.62 0.55 0.28 0.08"
