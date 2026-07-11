#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap AlienToxic.cpt"
send "worldLabel Alien Toxic"
water_profile 0.24 0.00 0.43 0.91 0.35 1.00 1.35 0.984 0.48 0.22 -0.22 0.17
send "crust off"
send "toy off"
send "physarum on"
send "abyss off"
send "rd on"
send "rd off"
send "rdClear"
# color cycling is button-triggered, not a world default (2026-07-09):
#send "colorCycle 15 30"
send "useContourLines off"
send "physarumColor 0.10 0.36 1.00 0.42 0.08 0.55"
