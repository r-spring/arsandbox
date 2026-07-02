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
send "waterColor 0.10 0.62 0.66"
send "waterReflectionColor 0.55 0.95 1.0"
send "useContourLines on"
send "contourLineSpacing 4.0"
send "colorCycle 0"
send "waterSpeed 1.2"
send "rainStrength 0.3"
echo "Coral Lagoon world applied."
exit 0
