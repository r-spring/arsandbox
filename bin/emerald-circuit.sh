#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap EmeraldCircuit.cpt"
send "worldLabel Emerald Circuit"
water_profile 0.00 0.18 0.08 1.00 0.35 0.91 0.50 0.985 0.18 0.55 -0.03 0.05
send "crust off"
send "toy off"
send "physarum off"
send "abyss on"
send "rd on"
reaction_profile 0.02 0.10 0.05 0.00 1.00 0.35 1.00 0.78 0.00 "rdRegime custom 0.026 0.078 0.058 0.063 0.061 0.064" 9 0.035
# color cycling is button-triggered, not a world default (2026-07-09):
send "useContourLines on"
send "contourLineSpacing 5.0"
send "physarumColor 0.00 1.00 0.35 0.55 0.40 0.08"
