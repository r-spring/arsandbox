#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap AlienToxic.cpt"
send "worldLabel Alien Toxic"
water_profile 0.26 1.00 0.08 0.62 1.00 0.16 1.35 0.984 0.48 0.22 -0.22 0.17
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
reaction_profile 0.06 0.20 0.04 0.60 1.00 0.10 0.80 0.40 1.00 "rdRegime custom 0.021 0.079 0.047 0.062 0.065 0.066" 8 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 15 30"
send "useContourLines off"
send "physarumColor 0.10 0.36 1.00 0.42 0.08 0.55"
