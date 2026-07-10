#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap TwilightZone.cpt"
send "worldLabel Twilight Zone"
water_profile 0.04 0.10 0.30 0.16 0.26 0.42 0.50 0.982 0.36 0.40 -0.06 0.10
send "crust off"
send "toy off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.10 0.06 0.28 0.35 0.90 1.00 0.65 0.70 1.00 "rdRegime custom 0.010 0.090 0.030 0.062 0.040 0.070" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 6 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 1.00 0.10 0.43 0.55 0.38 0.08"
