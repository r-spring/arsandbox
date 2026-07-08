#!/bin/bash
# Default world for the AR Sandbox.
# The stock SARndbox look: the standard HeightColorMap topographic palette with
# blue water and upstream default settings. Because worlds only override each
# other's knobs, this script explicitly resets every setting any world script
# touches (including waterAttenuation, which only lava-world changes).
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

echo "Switching to Default world..."
send "colorMap HeightColorMap.cpt"
send "physarumColor 0.10 1.00 0.45 0.08 0.37 0.55"
send "waterColor 0.0 0.0 1.0"
send "waterReflectionColor 1.0 1.0 1.0"
send "useContourLines on"
send "contourLineSpacing 0.75"
send "colorCycle 0"
send "waterSpeed 1.0"
send "rainStrength 0.25"
send "waterAttenuation 0.9921875"
send "worldLabel Default"
echo "Default world applied."
exit 0
