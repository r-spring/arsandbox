#!/bin/bash
# Alien Toxic world for the AR Sandbox.
# Dark purple lows bleeding into radioactive green highs, glowing toxic water,
# and a slow eerie color cycle. Run directly or via next-world.sh / previous-world.sh.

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

echo "Switching to Alien Toxic world..."
send "colorMap AlienToxic.cpt"
send "physarumColor 0.10 0.36 1.00 0.42 0.08 0.55"
send "waterColor 0.3 1.0 0.2"
send "waterReflectionColor 0.5 1.0 0.3"
send "useContourLines off"
send "rainStrength 0.6"
send "waterSpeed 1.2"
send "colorCycle 1 15"
send "worldLabel Alien Toxic"
echo "Alien Toxic world applied."
exit 0
