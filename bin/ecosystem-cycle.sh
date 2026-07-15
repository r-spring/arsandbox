#!/usr/bin/env bash
# Cycle the slime<->reaction ecosystem coupling presets from arcade-map.json
# (off -> predation -> aggressive -> mutualism -> off). Shared by the arcade
# daemon and the in-window Vrui key 9; index in /tmp/arsandbox-eco-state.
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIPE="$DIR/pipe.fifo"
STATE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-eco-state"
[ -p "$PIPE" ] || exit 0
# pipe_send: write stdin to the FIFO, but never hang if the app is down
# (an unread FIFO blocks writers forever; timeout covers that).
pipe_send() { timeout 2 bash -c 'cat > "$1"' _ "$PIPE" || echo "$(basename "$0"): pipe write timed out — is SARndbox running?" >&2; }


IDX=0
[ -f "$STATE" ] && IDX="$(cat "$STATE" 2>/dev/null)"
case "$IDX" in ''|*[!0-9]*) IDX=0 ;; esac

read -r NAME SENSE GRAZE FEED NEXT <<< "$(python3 - "$DIR/arcade-map.json" "$IDX" <<'PY'
import json, sys
presets = json.load(open(sys.argv[1]))["params"]["ecosystem_presets"]
nxt = (int(sys.argv[2]) + 1) % len(presets)
p = presets[nxt]
print(p.get("name", f"preset-{nxt}"), p.get("sense", 0), p.get("graze", 0), p.get("feed", 0), nxt)
PY
)"
[ -n "$NEXT" ] || exit 1
echo "$NEXT" > "$STATE"

{
	printf 'physarumSense %s\n' "$SENSE"
	printf 'rdGraze %s\n' "$GRAZE"
	printf 'rdTrailFeed %s\n' "$FEED"
} | pipe_send
echo "ecosystem-cycle: $NAME"
