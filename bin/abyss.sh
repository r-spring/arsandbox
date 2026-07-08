#!/bin/bash
# Abyss world for the AR Sandbox.
# Hadal trench: near-absolute black at depth, rising through indigo and violet to
# pale lavender peaks — ultra-sparse contour lines, near-still water. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Abyss world..."
send "colorMap Abyss.cpt"
send "physarumColor 1.00 0.10 0.62 0.55 0.28 0.08"
send "waterColor 0.09 0.06 0.21"
send "waterReflectionColor 0.56 0.51 0.67"
send "useContourLines on"
send "contourLineSpacing 10.0"
send "colorCycle 1 2"
send "waterSpeed 0.5"
send "rainStrength 0.1"
send "worldLabel The Abyss"
echo "Abyss world applied."
exit 0
