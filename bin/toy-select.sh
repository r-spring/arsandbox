#!/usr/bin/env bash
# Direct-select a shader toy by stem name (arg 1). Shared by the letter
# keys g/h/j/k/l in the Vrui per-app cfg. Syncs /tmp/arsandbox-current-toy
# to the toy's rotation index so the key-7 cycle continues from here.
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIPE="$DIR/pipe.fifo"
STATE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-current-toy"
NAME="$1"
[ -n "$NAME" ] || { echo "usage: toy-select.sh <ToyStem>" >&2; exit 1; }
[ -p "$PIPE" ] || exit 0
# pipe_send: write stdin to the FIFO, but never hang if the app is down
# (an unread FIFO blocks writers forever; timeout covers that).
pipe_send() { timeout 2 bash -c 'cat > "$1"' _ "$PIPE" || echo "$(basename "$0"): pipe write timed out — is SARndbox running?" >&2; }

mapfile -t TOYS < <(python3 -c "import json; print('\n'.join(json.load(open('$DIR/arcade-map.json'))['params']['toy_list']))" 2>/dev/null)
for i in "${!TOYS[@]}"; do
	[ "${TOYS[$i]}" = "$NAME" ] && echo "$i" > "$STATE"
done

OP="$(python3 -c "import json; print(json.load(open('$DIR/arcade-map.json'))['params'].get('toy_opacity', 1.0))" 2>/dev/null || echo 1.0)"
{
	printf 'toyBlend warp\n'
	printf 'toyOpacity %s\n' "$OP"
	printf 'toyLoad %s\n' "$NAME"
	printf 'toy on\n'
} | pipe_send
echo "toy-select: $NAME"
