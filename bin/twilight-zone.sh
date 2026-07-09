#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap TwilightZone.cpt"
send "worldLabel Twilight Zone"
water_profile 0.04 0.10 0.30 0.16 0.26 0.42 0.50 0.982 0.36 0.40 0.06 0.10
send "crust off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 1.00 0.58 0.42 0.20 0.86 0.92 0.68 0.52 0.92 "rdRegime custom 0.010 0.090 0.034 0.066 0.050 0.070" 8 0.035
send "colorCycle 6 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 1.00 0.10 0.43 0.55 0.38 0.08"
