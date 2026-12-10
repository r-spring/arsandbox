#!/usr/bin/env bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PIPE="$SCRIPT_DIR/pipe.fifo"

# Commands are queued and written to the pipe in ONE write when the script
# exits: the app reads many lines per frame, so the old per-command 0.12 s
# sleeps made every world switch take ~3 s and show half-built worlds.
CMDS=""
send() {
	CMDS+="$*"$'\n'
}

flush() {
	[ -n "$CMDS" ] || return 0
	if [ ! -p "$PIPE" ]; then
		echo "Control pipe not found: $PIPE"
		echo "Start the sandbox first, e.g.:  cd \"$SCRIPT_DIR\" && ./SARndbox -uhm -fpv -cp pipe.fifo"
		exit 1
	fi
	timeout 1 bash -c 'printf "%s" "$1" > "$PIPE"' _ "$CMDS" 2>/dev/null \
		|| echo "  (warning: could not send world commands within 1s - is the sandbox running?)"
	CMDS=""
}
trap flush EXIT

world_reset() {
	send "worldReset"
	# Blend is global adapter state: Mercury sets "screen", which whites out
	# every later world/toy if it sticks. Reset here; Mercury re-applies
	# screen AFTER its world_reset, so its certified look is unchanged.
	# Mix, not add: additive toys clip to white over the max-bright palettes.
	send "toyBlend warp"
}

water_profile() {
	send "waterColor $1 $2 $3"
	send "waterReflectionColor $4 $5 $6"
	send "waterSpeed $7"
	send "waterAttenuation $8"
	send "waterRoughness $9"
	send "waterAbsorption ${10}"
	# Arg 11 is an evaporation MAGNITUDE. The pipe's evaporationRate is a signed
	# water deposit (positive ADDS water every step), so always send it negated —
	# the app must never add water by itself:
	send "evaporationRate -${11#-}"
	send "rainStrength ${12}"
}

reaction_profile() {
	# An RD world: slime and reaction are mutually exclusive (policy 2026-07-10),
	# and rdRestart seeds without enabling, so switch both explicitly.
	send "physarum off"
	send "rd on"
	send "rdColor $1 $2 $3 $4 $5 $6 $7 $8 $9"
	send "${10}"
	send "rdRestart ${11} ${12}"
}
