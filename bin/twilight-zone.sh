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
send "waterColor 0.03 0.10 0.34"
send "waterReflectionColor 0.15 0.28 0.55"
send "useContourLines off"
send "colorCycle 1 4"
send "waterSpeed 0.6"
send "rainStrength 0.15"
echo "Twilight Zone world applied."
exit 0
