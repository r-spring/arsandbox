#!/bin/bash
# Kelp Forest world for the AR Sandbox.
# Deep drop-off: dark emerald depths rising through olive greens to pale canopy,
# slow drifting water with medium contour lines. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Kelp Forest world..."
send "colorMap KelpForest.cpt"
send "physarumColor 0.10 0.79 1.00 0.19 0.08 0.55"
send "waterColor 0.08 0.34 0.16"
send "waterReflectionColor 0.75 0.62 0.30"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "colorCycle 1 3"
send "waterSpeed 0.8"
send "rainStrength 0.2"
send "worldLabel Kelp Forest"
echo "Kelp Forest world applied."
exit 0
