#!/usr/bin/env bash
# Clear the shader-toy overlay and reset the shared cycle index so the next
# toy-next.sh engage starts from the first toy (with blend/opacity reset).
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIPE="$DIR/pipe.fifo"
[ -p "$PIPE" ] || exit 0
# pipe_send: write stdin to the FIFO, but never hang if the app is down
# (an unread FIFO blocks writers forever; timeout covers that).
pipe_send() { timeout 2 bash -c 'cat > "$1"' _ "$PIPE" || echo "$(basename "$0"): pipe write timed out — is SARndbox running?" >&2; }

printf 'toy off\n' | pipe_send
echo "-1" > "/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-current-toy"
echo "toy-off"
