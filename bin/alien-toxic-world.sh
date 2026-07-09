#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap AlienToxic.cpt"
send "worldLabel Alien Toxic"
water_profile 0.26 1.00 0.08 0.62 1.00 0.16 1.35 0.984 0.48 0.22 0.22 0.34
send "crust off"
send "physarum on"
send "abyss off"
send "rd on"
reaction_profile 0.55 0.08 0.72 1.00 0.42 0.05 0.00 0.88 0.92 "rdRegime custom 0.021 0.079 0.047 0.062 0.065 0.066" 8 0.035
send "colorCycle 15 30"
send "useContourLines off"
send "physarumColor 0.10 0.36 1.00 0.42 0.08 0.55"
