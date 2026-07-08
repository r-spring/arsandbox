#!/bin/bash
# Bioluminescence world for the AR Sandbox.
# Midnight showpiece: near-black depths erupt in cyan, electric blue, and hot pink
# at the surface — fast color cycling, minimal water. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Bioluminescence world..."
send "colorMap Bioluminescence.cpt"
send "physarumColor 1.00 0.10 0.55 0.55 0.32 0.08"
send "waterColor 0.00 0.12 0.11"
send "waterReflectionColor 0.00 0.62 0.62"
send "useContourLines on"
send "contourLineSpacing 6.0"
send "colorCycle 1 12"
send "waterSpeed 0.5"
send "rainStrength 0.1"
send "worldLabel Bioluminescence"
echo "Bioluminescence world applied."
exit 0
