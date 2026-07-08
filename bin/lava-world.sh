#!/bin/bash
# Living Lava world for the AR Sandbox.
# Volcanic Inferno colormap with red-dominant "water" that triggers the
# shader's lava mode: dark crust, incandescent cracks, slow viscous creep.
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

echo "Switching to Living Lava world..."
send "colorMap VolcanicInferno.cpt"
send "physarumColor 0.10 0.73 1.00 0.22 0.08 0.55"
send "waterColor 0.9 0.25 0.05"
send "waterReflectionColor 1.0 0.8 0.3"
send "waterSpeed 0.35"
send "waterAttenuation 0.97"
send "rainStrength 0.4"
send "useContourLines off"
send "colorCycle 0"
send "worldLabel Lava World"
echo "Living Lava world applied."
exit 0
