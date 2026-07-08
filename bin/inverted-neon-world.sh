#!/bin/bash
# Inverted Neon world for the AR Sandbox.
# The photo-negative of neon.sh: every neon hue flipped, dark inverted water,
# and a fast color cycle for a vivid strobing look.
# Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Inverted Neon world..."
send "colorMap InvertedNeon.cpt"
send "physarumColor 1.00 0.55 0.10 0.32 0.55 0.08"
send "waterColor 0.0 0.1 0.2"
send "waterReflectionColor 0.2 0.0 0.3"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "colorCycle 1 45"
send "worldLabel Inverted Neon"
echo "Inverted Neon world applied."
exit 0
