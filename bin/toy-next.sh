#!/usr/bin/env bash
# Cycle the shader-toy overlay to the next toy (never lands on "off").
# Shared by the arcade daemon (toy_next) and the in-window Vrui key 7 so
# panel and keyboard advance the SAME index (/tmp/arsandbox-current-toy).
# First engage also resets blend/opacity: additive blending clips to white
# over the max-bright palettes, so the layer always starts in "mix".
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIPE="$DIR/pipe.fifo"
STATE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-current-toy"
[ -p "$PIPE" ] || exit 0
# pipe_send: write stdin to the FIFO, but never hang if the app is down
# (an unread FIFO blocks writers forever; timeout covers that).
pipe_send() { timeout 2 bash -c 'cat > "$1"' _ "$PIPE" || echo "$(basename "$0"): pipe write timed out — is SARndbox running?" >&2; }


mapfile -t TOYS < <(python3 -c "import json; print('\n'.join(json.load(open('$DIR/arcade-map.json'))['params']['toy_list']))" 2>/dev/null)
[ "${#TOYS[@]}" -gt 0 ] || exit 1

IDX=-1
[ -f "$STATE" ] && IDX="$(cat "$STATE" 2>/dev/null)"
case "$IDX" in ''|*[!0-9-]*) IDX=-1 ;; esac
FIRST=0
[ "$IDX" -lt 0 ] && FIRST=1
IDX=$(( (IDX + 1) % ${#TOYS[@]} ))
echo "$IDX" > "$STATE"

{
	if [ "$FIRST" = 1 ]; then
		OP="$(python3 -c "import json; print(json.load(open('$DIR/arcade-map.json'))['params'].get('toy_opacity', 0.85))" 2>/dev/null || echo 0.85)"
		printf 'toyBlend warp\n'
		printf 'toyOpacity %s\n' "$OP"
	fi
	printf 'toyLoad %s\n' "${TOYS[$IDX]}"
	printf 'toy on\n'
} | pipe_send
echo "toy-next: ${TOYS[$IDX]} ($((IDX + 1))/${#TOYS[@]})"
