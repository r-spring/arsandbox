#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap CoralLagoon.cpt"
send "worldLabel Coral Lagoon"
water_profile 0.00 0.27 0.82 1.00 0.50 0.43 0.85 0.996 0.20 0.12 -0.04 0.11
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
send "rd off"
send "rdClear"
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 10 30"
send "useContourLines on"
send "contourLineSpacing 4.0"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
