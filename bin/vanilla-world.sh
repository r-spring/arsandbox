#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$SCRIPT_DIR/world-lib.sh"

# The stock SARndbox look: Kreylos's original topographic HeightColorMap
# (etc/VanillaTopo.cpt, copied verbatim from upstream) plus the compiled-in
# defaults — pure blue water with white reflection, speed 1.0, damping 1/128,
# no roughness/absorption/evaporation, rain 0.25, contours at 0.75 — and no
# overlays or color cycling.
world_reset
send "colorMap VanillaTopo.cpt"
send "colorCycle 0"
send "worldLabel Vanilla"
water_profile 0.0 0.0 1.0  1.0 1.0 1.0  1.0 0.0078125 0.0 0.0 0.0 0.25
send "crust off"
send "physarum off"
send "abyss off"
send "rd off"
# Reaction overlay stays off; restore its shader-default hues anyway so a
# later manual "rd on" shows the stock palette:
send "rdColor 0.5 0.45 0.6 0.9 0.8 0.4 0.3 0.8 0.7"
send "useContourLines on"
send "contourLineSpacing 0.75"
