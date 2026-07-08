#!/bin/bash
# Volcanic Inferno world for the AR Sandbox.
# Near-black basalt depths rising through molten reds to white-hot peaks,
# fast-flowing glowing "lava" water. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Volcanic Inferno world..."
send "colorMap VolcanicInferno.cpt"
send "physarumColor 0.10 0.73 1.00 0.22 0.08 0.55"
send "waterColor 1.0 0.35 0.0"
send "waterReflectionColor 1.0 0.6 0.1"
send "useContourLines off"
send "rainStrength 0.8"
send "waterSpeed 1.5"
send "waterAttenuation 0.5"
send "colorCycle 0"
send "worldLabel Volcanic Inferno"
echo "Volcanic Inferno world applied."
exit 0
