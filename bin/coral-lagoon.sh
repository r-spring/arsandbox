#!/bin/bash
# Coral Lagoon world for the AR Sandbox.
# Sunlit shallows: warm turquoise depths rising through sandy shores to coral pinks,
# gentle water with soft contour lines. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Coral Lagoon world..."
send "colorMap CoralLagoon.cpt"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
send "waterColor 0.00 0.33 0.33"
send "waterReflectionColor 0.92 0.50 0.54"
send "useContourLines on"
send "contourLineSpacing 4.0"
send "colorCycle 0"
send "waterSpeed 1.2"
send "rainStrength 0.3"
send "worldLabel Coral Lagoon"
echo "Coral Lagoon world applied."
exit 0
