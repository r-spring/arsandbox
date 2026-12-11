#!/bin/bash
###############################################################################
# Run SARndbox off a fully SYNTHETIC Kinect stream — no physical Kinect, no
# calibration. By default, renders one island modelled on Maui (West Maui and
# Haleakala joined by a low isthmus, no slope steeper than dry sand holds) inside
# a +14cm perimeter ridge, as a real 30fps stream. The control pipe is enabled so you can drive worlds / color
# animations / fistbump via bin/*.sh scripts and pipe commands.
# The synthetic box layout is passed via -slf, so the live calibration file
# etc/BoxLayout.txt is never touched.
#
# Usage:
#   tools/run-synth.sh [seconds] [-- extra SARndbox args]
#   tools/run-synth.sh regen [seconds]     # force-regenerate the stream
#
# Environment:
#   SANDBOX_GPU=nvidia   render via NVIDIA PRIME offload (sets
#                        __NV_PRIME_RENDER_OFFLOAD=1 and
#                        __GLX_VENDOR_LIBRARY_NAME=nvidia); unset = default GPU
#   SANDBOX_OUTPUT=VGA-1 output to pin SARndbox to when present; unset = VGA-1
#
# Examples:
#   tools/run-synth.sh                 # 60s Maui stream (generated if missing or older than the generator), run
#   tools/run-synth.sh regen 120       # regenerate a 120s Maui stream, then run
#   SYNTH_SCENE=abyss tools/run-synth.sh   # run the whale/squid abyss test stream
#   SANDBOX_GPU=nvidia tools/run-synth.sh   # run on the NVIDIA GPU via PRIME
###############################################################################
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"   # arsandbox-5.1 root
cd "$DIR"
export LD_LIBRARY_PATH=/usr/local/lib:${LD_LIBRARY_PATH:-}

REGEN=0
if [ "${1:-}" = "regen" ]; then REGEN=1; shift; fi
SECS="${1:-60}"; [ $# -ge 1 ] && shift || true

# Scene selection: SYNTH_SCENE=maui (default: one island modelled on Maui;
# "natural" is an alias), maui2 (a looser, steeper Maui with Kahoolawe and
# Molokini; not shapeable in real sand), islands (three identical islands), ramp, abyss, islandmorph, volcano,
# or the easter-egg test scenes crater/twinpeaks/flat/deeppit (EGG-1/2/4/5;
# EGG-3 Lagoon needs poured water -- use crater + the rain tool).
# Each scene keeps its own stream files.
SCENE="${SYNTH_SCENE:-maui}"
[ "$SCENE" = "natural" ] && SCENE=maui
if [ "$SCENE" = "ramp" ]; then PFX=tools/synth; else PFX="tools/synth-$SCENE"; fi

# Rebuild the generator when its source is newer: an old binary silently falls back to the ramp scene for a scene it does not know.
if [ ! -x tools/synth-kinect ] || [ tools/synth-kinect.cpp -nt tools/synth-kinect ]; then
	echo "Building tools/synth-kinect..."
	g++ -O2 -o tools/synth-kinect tools/synth-kinect.cpp $(pkg-config --cflags Vrui) $(pkg-config --libs Vrui) \
		-L/usr/local/lib/x86_64-linux-gnu/Vrui-14.1 -lKinect -lVideo
fi

# A stream older than the generator was made by an older scene: regenerate it.
if [ ! -f "$PFX.depth" ] || [ ! -f "$PFX.color" ] || [ "$REGEN" = "1" ] || [ tools/synth-kinect -nt "$PFX.depth" ]; then
	echo "Generating ${SECS}s synthetic stream ($PFX.color/.depth, scene=$SCENE)..."
	tools/synth-kinect "$SECS" "$PFX" "$SCENE"
fi

if [ "${SANDBOX_GPU:-}" = "nvidia" ]; then
	export __NV_PRIME_RENDER_OFFLOAD=1
	export __GLX_VENDOR_LIBRARY_NAME=nvidia
	echo "GPU mode: NVIDIA PRIME render offload"
else
	echo "GPU mode: default (set SANDBOX_GPU=nvidia for NVIDIA PRIME offload)"
fi

echo "Launching SARndbox on the synthetic stream (windowed; press Esc to quit, F11 fullscreen)."
echo "Control pipe: bin/pipe.fifo — try:  bin/next-world.sh   or   printf 'colorCycle 1 15\\n' > bin/pipe.fifo"

place_window_on_output()
{
	local output="${SANDBOX_OUTPUT:-VGA-1}"
	command -v xrandr >/dev/null || return 0
	command -v xwininfo >/dev/null || return 0
	command -v python3 >/dev/null || return 0

	local mon dims
	mon="$(xrandr --listmonitors 2>/dev/null | awk -v out="$output" '$NF==out {print $(NF-1); exit}')"
	[ -n "$mon" ] || return 0
	dims="$(printf '%s\n' "$mon" | sed -E 's#^([0-9]+)/[0-9]+x([0-9]+)/[0-9]+\+(-?[0-9]+)\+(-?[0-9]+)$#\1 \2 \3 \4#')"
	[ "$dims" != "$mon" ] || return 0

	# Only consider windows that appear after this point, so a parallel
	# instance's existing window is never moved:
	local before
	before="$(xwininfo -root -tree 2>/dev/null | awk '/"SARndbox"/ {print $1}' | tr '\n' ' ')"
	(
		set -- $dims
		local w="$1" h="$2" x="$3" y="$4" wid
		for _ in $(seq 1 80); do
			wid="$(xwininfo -root -tree 2>/dev/null | awk -v skip="$before" 'BEGIN{n=split(skip,a," ");for(i=1;i<=n;i++)s[a[i]]=1} /"SARndbox"/ && !($1 in s) {print $1; exit}')"
			if [ -n "$wid" ]; then
				python3 - "$wid" "$x" "$y" "$w" "$h" >/dev/null 2>&1 <<'PY' || true
import ctypes
import sys
import time

try:
    win_s, x_s, y_s, w_s, h_s = sys.argv[1:]
    win = int(win_s, 0)
    x, y, w, h = map(int, (x_s, y_s, w_s, h_s))
    xlib = ctypes.cdll.LoadLibrary("libX11.so.6")
except Exception:
    raise SystemExit(0)

Display = ctypes.c_void_p
Window = ctypes.c_ulong
Atom = ctypes.c_ulong
Bool = ctypes.c_int

class XClientMessageData(ctypes.Union):
    _fields_ = [("b", ctypes.c_char * 20), ("s", ctypes.c_short * 10), ("l", ctypes.c_long * 5)]

class XClientMessageEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("serial", ctypes.c_ulong),
        ("send_event", Bool),
        ("display", Display),
        ("window", Window),
        ("message_type", Atom),
        ("format", ctypes.c_int),
        ("data", XClientMessageData),
    ]

xlib.XOpenDisplay.argtypes = [ctypes.c_char_p]
xlib.XOpenDisplay.restype = Display
xlib.XDefaultRootWindow.argtypes = [Display]
xlib.XDefaultRootWindow.restype = Window
xlib.XInternAtom.argtypes = [Display, ctypes.c_char_p, Bool]
xlib.XInternAtom.restype = Atom
xlib.XSendEvent.argtypes = [Display, Window, Bool, ctypes.c_long, ctypes.POINTER(XClientMessageEvent)]
xlib.XMoveResizeWindow.argtypes = [Display, Window, ctypes.c_int, ctypes.c_int, ctypes.c_uint, ctypes.c_uint]
xlib.XFlush.argtypes = [Display]
xlib.XCloseDisplay.argtypes = [Display]

d = xlib.XOpenDisplay(None)
if not d:
    raise SystemExit(0)

root = xlib.XDefaultRootWindow(d)
state = xlib.XInternAtom(d, b"_NET_WM_STATE", False)
max_h = xlib.XInternAtom(d, b"_NET_WM_STATE_MAXIMIZED_HORZ", False)
max_v = xlib.XInternAtom(d, b"_NET_WM_STATE_MAXIMIZED_VERT", False)
mask = (1 << 19) | (1 << 20)

for _ in range(5):
    ev = XClientMessageEvent()
    ev.type = 33
    ev.send_event = 1
    ev.display = d
    ev.window = Window(win)
    ev.message_type = state
    ev.format = 32
    ev.data.l[0] = 0
    ev.data.l[1] = max_h
    ev.data.l[2] = max_v
    ev.data.l[3] = 1
    xlib.XSendEvent(d, root, False, mask, ctypes.byref(ev))
    xlib.XMoveResizeWindow(d, Window(win), x, y, w, h)
    xlib.XFlush(d)
    time.sleep(0.15)

xlib.XCloseDisplay(d)
PY
				break
			fi
			sleep 0.25
		done
	) &
}

# Keep Vrui's stdin command dispatcher from seeing immediate EOF when this
# launcher is started detached by giving stdin an open, idle FIFO.
STDIN_FIFO=bin/stdin-keepalive.fifo
[ -p "$STDIN_FIFO" ] || mkfifo "$STDIN_FIFO"
exec 9<> "$STDIN_FIFO"

# Hold the custom control pipe open for the app's lifetime too. Open it
# READ-WRITE (<>) so the holder attaches instantly without blocking for a
# reader; SARndbox also self-holds this FIFO, but the helper keeps older builds
# and shell scripts happy.
[ -p bin/pipe.fifo ] || mkfifo bin/pipe.fifo
sleep 100000 <> bin/pipe.fifo &
PIPE_KEEPALIVE=$!
cleanup()
{
	kill "$PIPE_KEEPALIVE" 2>/dev/null || true
	exec 9>&- 2>/dev/null || true
}
trap cleanup EXIT

# Name this launch's window "SARndbox [<worktree>:<scene>]" so parallel
# instances from different worktrees are tellable apart, and record its
# X window id for capture/automation. Only windows that appear AFTER this
# point are considered, so a pre-existing instance is never touched.
name_window_when_up()
{
	command -v xwininfo >/dev/null || return 0
	command -v python3 >/dev/null || return 0
	local title="$1" widfile="$2" before
	before="$(xwininfo -root -tree 2>/dev/null | awk '/"SARndbox"/ {print $1}' | tr '\n' ' ')"
	(
		local wid=""
		for _ in $(seq 1 120); do
			wid="$(xwininfo -root -tree 2>/dev/null | awk -v skip="$before" 'BEGIN{n=split(skip,a," ");for(i=1;i<=n;i++)s[a[i]]=1} /"SARndbox"/ && !($1 in s) {print $1; exit}')"
			[ -n "$wid" ] && break
			sleep 0.5
		done
		[ -n "$wid" ] || exit 0
		echo "$wid" > "$widfile"
		python3 - "$wid" "$title" <<'PY' 2>/dev/null || true
import sys
from Xlib import display
d=display.Display()
w=d.create_resource_object('window',int(sys.argv[1],0))
w.set_wm_name(sys.argv[2])
try:
    w.change_property(d.intern_atom('_NET_WM_NAME'),d.intern_atom('UTF8_STRING'),8,sys.argv[2].encode())
except Exception:
    pass
d.flush()
PY
	) &
}

INSTANCE="$(basename "$DIR")"
name_window_when_up "SARndbox [$INSTANCE:$SCENE]" "/tmp/arsandbox-$INSTANCE.wid"

place_window_on_output
./bin/SARndbox -f "$PFX" -uhm -slf "$DIR/$PFX-boxlayout.txt" -cp bin/pipe.fifo "$@" <&9
