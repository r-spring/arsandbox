#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap ElectricStorm.cpt"
send "worldLabel Electric Storm"
water_profile 0.16 0.00 0.37 0.63 0.35 0.94 1.10 0.975 0.40 0.50 -0.04 0.05
send "crust off"
send "toy off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.02 0.03 0.12 0.00 0.94 1.00 0.55 0.30 0.95 "rdRegime custom 0.014 0.088 0.035 0.066 0.045 0.070" 10 0.030
# color cycling is button-triggered, not a world default (2026-07-09):
send "useContourLines on"
send "contourLineSpacing 6.0"
send "physarumColor 0.00 0.94 1.00 0.35 0.20 0.60"
