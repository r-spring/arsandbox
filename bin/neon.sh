#!/bin/bash
# Neon world script: switch to the NeonRainbow colormap.
# Anchors the control pipe next to this script (like the other world scripts)
# so it works no matter the caller's working directory.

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

send "colormap NeonRainbow.cpt"
send "physarumColor 0.10 0.55 1.00 0.32 0.08 0.55"
send "useContourLines on"
send "contourLineSpacing 5.0"
send "worldLabel Neon"
exit 0
