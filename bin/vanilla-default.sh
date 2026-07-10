#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

world_reset
send "colorMap HeightColorMap.cpt"
send "worldLabel Classic"
water_profile 0.00 0.22 0.95 0.82 0.92 1.00 1.00 0.9921875 0.35 0.18 -0.05 0.20
send "rd off"
send "physarum off"
send "crust off"
send "abyss off"
send "colorCycle 0"
send "toy off"
send "physarumSense 0"
send "rdGraze 0"
send "rdTrailFeed 0"
send "useContourLines on"
send "contourLineSpacing 0.75"
