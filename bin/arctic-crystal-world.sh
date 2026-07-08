#!/bin/bash
# Arctic Crystal world for the AR Sandbox.
# Icy navy depths fading to crystalline white peaks, slow near-frozen water,
# tight contour lines. Run directly or via next-world.sh / previous-world.sh.

export PIPE="$(cd "$(dirname "$0")" && pwd)/pipe.fifo"

send() {
	if [ ! -p "$PIPE" ]; then
		echo "Control pipe not found: $PIPE"
		echo "Start the sandbox first, e.g.:  cd $(dirname "$PIPE") && ./SARndbox -uhm -fpv -cp pipe.fifo"
		exit 1
	fi
	# Write one command, but never block longer than 1s if nothing is reading the pipe.
	timeout 1 bash -c 'printf "%s\n" "$1" > "$PIPE"' _ "$*" 2>/dev/null \
		|| echo "  (warning: could not send '$*' within 1s - is the sandbox running?)"
	sleep 0.12
}

echo "Switching to Arctic Crystal world..."
send "colorMap ArcticCrystal.cpt"
send "physarumColor 1.00 0.10 0.25 0.55 0.47 0.08"
send "waterColor 0.6 0.85 1.0"
send "waterReflectionColor 0.8 0.95 1.0"
send "useContourLines on"
send "contourLineSpacing 3.0"
send "rainStrength 0.3"
send "waterSpeed 0.7"
send "colorCycle 0"
send "worldLabel Arctic Crystal"
echo "Arctic Crystal world applied."
exit 0
