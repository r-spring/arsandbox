#!/bin/bash
# Twilight Zone world for the AR Sandbox.
# Mesopelagic: midnight blues fading to steel at the surface, haunting slow drift,
# no contour lines — all depth blur. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Twilight Zone world..."
send "colorMap TwilightZone.cpt"
send "physarumColor 1.00 0.10 0.43 0.55 0.38 0.08"
send "waterColor 0.16 0.25 0.45"
send "waterReflectionColor 0.24 0.68 0.77"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "colorCycle 1 4"
send "waterSpeed 0.6"
send "rainStrength 0.15"
send "worldLabel Twilight Zone"
echo "Twilight Zone world applied."
exit 0
