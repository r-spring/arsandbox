#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap ArcticCrystal.cpt"
send "worldLabel Arctic Crystal"
water_profile 0.58 0.86 1.00 0.82 0.96 1.00 0.45 0.996 0.12 0.10 0.02 0.12
send "crust on"
send "physarum off"
send "abyss off"
send "rd on"
reaction_profile 0.82 0.05 0.16 1.00 0.78 0.18 0.08 0.18 0.70 "rdRegime custom 0.009 0.091 0.033 0.067 0.048 0.070" 8 0.035
send "colorCycle 9 30"
send "useContourLines on"
send "contourLineSpacing 3.0"
send "physarumColor 1.00 0.10 0.25 0.55 0.47 0.08"
