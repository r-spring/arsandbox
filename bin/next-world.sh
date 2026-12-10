#!/usr/bin/env bash

# Optional arg: step through the rotation (default +1; previous-world.sh passes -1).
STEP="${1:-1}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORLDS_LIST="$ROOT/etc/worlds.list"
STATE_FILE="/tmp/arsandbox-${ROOT##*/}-current-world"

if [ ! -f "$WORLDS_LIST" ]; then
	echo "Error: World list file not found: $WORLDS_LIST"
	exit 1
fi

WORLDS=()
while IFS= read -r entry; do
	[ -n "$entry" ] || continue
	case "$entry" in \#*) continue ;; esac
	WORLDS+=("$entry")
done < "$WORLDS_LIST"

if [ "${#WORLDS[@]}" -eq 0 ]; then
	echo "Error: No worlds found in $WORLDS_LIST"
	exit 1
fi

CURRENT_INDEX=0
if [ -f "$STATE_FILE" ]; then
	CURRENT_INDEX="$(<"$STATE_FILE")" 2>/dev/null
	if ! [[ "$CURRENT_INDEX" =~ ^[0-9]+$ ]]; then
		CURRENT_INDEX=0
	fi
fi
CURRENT_INDEX=$(( CURRENT_INDEX % ${#WORLDS[@]} ))

NEXT_INDEX=$(( ((CURRENT_INDEX + STEP) % ${#WORLDS[@]} + ${#WORLDS[@]}) % ${#WORLDS[@]} ))
echo "$NEXT_INDEX" > "$STATE_FILE"

ENTRY="${WORLDS[$NEXT_INDEX]}"
case "$ENTRY" in
	/*) WORLD_SCRIPT="$ENTRY" ;;
	*) WORLD_SCRIPT="$ROOT/$ENTRY" ;;
esac

if [ ! -f "$WORLD_SCRIPT" ]; then
	echo "Error: World script not found: $WORLD_SCRIPT"
	exit 1
fi

if [ ! -x "$WORLD_SCRIPT" ]; then
	echo "Warning: World script is not executable: $WORLD_SCRIPT"
	chmod +x "$WORLD_SCRIPT"
fi

echo "Switching to world $((NEXT_INDEX + 1)) of ${#WORLDS[@]}: $(basename "$WORLD_SCRIPT")"
exec "$WORLD_SCRIPT"
