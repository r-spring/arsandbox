#!/bin/bash
# Hydrothermal Vents world for the AR Sandbox.
# Black smokers: near-black basalt depths flare to searing orange and gold at the surface,
# slow dark water. Run directly or via next-world.sh / previous-world.sh.

export PIPE="$(cd "$(dirname "$0")" && pwd)/pipe.fifo"

send() {
	if [ ! -p "$PIPE" ]; then
		echo "Control pipe not found: $PIPE"
		echo "Start the sandbox first, e.g.:  cd $(dirname "$PIPE") && ./SARndbox -uhm -fpv -cp pipe.fifo"
		exit 1
	fi
	timeout 1 bash -c 'printf "%s\n" "$1" > "$PIPE"' _ "$*" 2>/dev/null \
		|| echo "  (warning: could not send '$*' within 1s - is the sandbox running?)"
	sleep 0.12
}

echo "Switching to Hydrothermal Vents world..."
send "colorMap HydrothermalVents.cpt"
send "physarumColor 0.10 0.93 1.00 0.12 0.08 0.55"
send "waterColor 0.22 0.09 0.04"
send "waterReflectionColor 0.80 0.46 0.00"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "colorCycle 1 6"
send "waterSpeed 0.7"
send "rainStrength 0.15"
send "worldLabel Hydrothermal Vents"
echo "Hydrothermal Vents world applied."
exit 0
