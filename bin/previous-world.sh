#!/usr/bin/env bash

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORLDS_LIST="$ROOT/etc/worlds.list"
STATE_FILE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-current-world"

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
	CURRENT_INDEX="$(cat "$STATE_FILE" 2>/dev/null || echo 0)"
	if ! [[ "$CURRENT_INDEX" =~ ^[0-9]+$ ]]; then
		CURRENT_INDEX=0
	fi
fi

if [ "$CURRENT_INDEX" -eq 0 ]; then
	PREV_INDEX=$(( ${#WORLDS[@]} - 1 ))
else
	PREV_INDEX=$(( CURRENT_INDEX - 1 ))
fi
echo "$PREV_INDEX" > "$STATE_FILE"

ENTRY="${WORLDS[$PREV_INDEX]}"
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

echo "Switching to world $((PREV_INDEX + 1)) of ${#WORLDS[@]}: $(basename "$WORLD_SCRIPT")"
exec "$WORLD_SCRIPT"
