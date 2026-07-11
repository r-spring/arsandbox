#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap KelpForest.cpt"
send "worldLabel Kelp Forest"
water_profile 0.00 0.27 0.43 0.78 0.50 1.00 0.55 0.986 0.42 0.30 -0.08 0.08
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
send "rd off"
send "rdClear"
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 7 30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.10 0.79 1.00 0.19 0.08 0.55"
