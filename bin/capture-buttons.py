#!/usr/bin/env python3
"""
capture-buttons.py — Print raw joydev button/axis events from /dev/input/js0.

Use this to discover which physical arcade button corresponds to which
button number, then update arcade-map.json accordingly.

Usage:
  capture-buttons.py [--device /dev/input/js0]

Press each physical button in turn and note the number printed.  Press
Ctrl-C to quit.  If the device is absent the script waits and retries
every 2 seconds.
"""

import argparse
import os
import struct
import sys
import time

_EVENT_FMT  = "<IhBB"
_EVENT_SIZE = struct.calcsize(_EVENT_FMT)

JS_EVENT_BUTTON = 0x01
JS_EVENT_AXIS   = 0x02
JS_EVENT_INIT   = 0x80

RECONNECT_INTERVAL = 2.0


def decode_event(buf: bytes):
    return struct.unpack(_EVENT_FMT, buf)


def open_device(device: str):
    """Try to open the joystick device; return fd or None."""
    try:
        fd = os.open(device, os.O_RDONLY)
        print(f"[capture] Opened {device} — press buttons to identify them. Ctrl-C to quit.",
              flush=True)
        return fd
    except FileNotFoundError:
        return None
    except PermissionError:
        print(f"[capture] Permission denied on {device}.  "
              f"Try: sudo chmod a+r {device}", file=sys.stderr)
        return None
    except OSError as exc:
        print(f"[capture] Cannot open {device}: {exc}", file=sys.stderr)
        return None


def run(device: str):
    fd = None
    buf = b""
    waiting_printed = False

    try:
        while True:
            if fd is None:
                fd = open_device(device)
                if fd is None:
                    if not waiting_printed:
                        print(f"[capture] Waiting for {device} ...", flush=True)
                        waiting_printed = True
                    time.sleep(RECONNECT_INTERVAL)
                    continue
                waiting_printed = False
                buf = b""

            try:
                chunk = os.read(fd, _EVENT_SIZE * 4)
            except OSError as exc:
                print(f"[capture] Read error: {exc} — reconnecting", flush=True)
                try:
                    os.close(fd)
                except OSError:
                    pass
                fd = None
                continue

            if not chunk:
                print(f"[capture] Device disconnected, waiting...", flush=True)
                try:
                    os.close(fd)
                except OSError:
                    pass
                fd = None
                time.sleep(RECONNECT_INTERVAL)
                continue

            buf += chunk
            while len(buf) >= _EVENT_SIZE:
                _t, value, etype, number = decode_event(buf[:_EVENT_SIZE])
                buf = buf[_EVENT_SIZE:]

                # Skip INIT synthetic events
                if etype & JS_EVENT_INIT:
                    continue

                if etype & JS_EVENT_BUTTON:
                    state = "pressed" if value == 1 else "released"
                    print(f"BUTTON {number} {state}", flush=True)
                elif etype & JS_EVENT_AXIS:
                    print(f"AXIS   {number} = {value}", flush=True)

    except KeyboardInterrupt:
        print("\n[capture] Done.", flush=True)
    finally:
        if fd is not None:
            try:
                os.close(fd)
            except OSError:
                pass


def main():
    parser = argparse.ArgumentParser(
        prog="capture-buttons.py",
        description="Print raw joydev events to identify arcade button numbers.",
    )
    parser.add_argument(
        "--device",
        default="/dev/input/js0",
        metavar="PATH",
        help="Joystick device path (default: /dev/input/js0).",
    )
    args = parser.parse_args()
    run(args.device)


if __name__ == "__main__":
    main()
