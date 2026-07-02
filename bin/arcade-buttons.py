#!/usr/bin/env python3
"""
arcade-buttons.py — DragonRise USB joystick → SARndbox control-pipe daemon.

Maps physical arcade buttons (joydev /dev/input/js0) to sandbox actions:
  next_world, prev_world, add_water, reduce_water,
  cycle_faster, cycle_slower, wave_burst

Usage:
  arcade-buttons.py [--selftest] [--help]

  Normal mode: connects to /dev/input/js0, runs until killed (Ctrl-C or SIGTERM).
  --selftest:  runs with a mock sender (no hardware, no FIFO), prints PASS/FAIL.
"""

import argparse
import json
import logging
import os
import struct
import subprocess
import sys
import time

# ---------------------------------------------------------------------------
# Logging
# ---------------------------------------------------------------------------

logging.basicConfig(
    stream=sys.stderr,
    level=logging.INFO,
    format="%(asctime)s [arcade] %(levelname)s: %(message)s",
    datefmt="%Y-%m-%dT%H:%M:%S",
)
log = logging.getLogger("arcade")

# ---------------------------------------------------------------------------
# Linux joydev protocol
# ---------------------------------------------------------------------------

_EVENT_FMT = "<IhBB"        # uint32 time, int16 value, uint8 type, uint8 number
_EVENT_SIZE = struct.calcsize(_EVENT_FMT)  # 8 bytes

JS_EVENT_BUTTON = 0x01
JS_EVENT_AXIS   = 0x02
JS_EVENT_INIT   = 0x80


def decode_event(buf: bytes):
    """Decode one 8-byte joydev event.  Returns (time_ms, value, type, number)."""
    return struct.unpack(_EVENT_FMT, buf)


# ---------------------------------------------------------------------------
# Sender — wraps all side-effecting I/O so tests can swap it out
# ---------------------------------------------------------------------------

class Sender:
    """Real sender: writes to the FIFO and runs world scripts via subprocess."""

    def __init__(self, bin_dir: str):
        self._pipe = os.path.join(bin_dir, "pipe.fifo")
        self._bin_dir = bin_dir
        self._last_send = 0.0

    def _throttle(self):
        now = time.monotonic()
        gap = now - self._last_send
        if gap < 0.05:
            time.sleep(0.05 - gap)
        self._last_send = time.monotonic()

    def send(self, cmd: str):
        """Write a single text command line to the FIFO (non-blocking)."""
        self._throttle()
        try:
            fd = os.open(self._pipe, os.O_WRONLY | os.O_NONBLOCK)
            try:
                os.write(fd, (cmd + "\n").encode())
            finally:
                os.close(fd)
            log.info("pipe << %s", cmd)
        except FileNotFoundError:
            log.warning("pipe not found (%s) — is SARndbox running?", self._pipe)
        except OSError as exc:
            import errno as _errno
            if exc.errno == _errno.ENXIO:
                log.warning("pipe has no reader (ENXIO) — is SARndbox running?")
            else:
                log.warning("pipe write error: %s", exc)

    def run_script(self, script_name: str):
        """Run a world-switching script from bin/."""
        path = os.path.join(self._bin_dir, script_name)
        log.info("running %s", path)
        try:
            subprocess.Popen([path], close_fds=True)
        except (FileNotFoundError, PermissionError) as exc:
            log.warning("cannot run %s: %s", path, exc)


class MockSender:
    """Test-only sender: records commands instead of sending them."""

    def __init__(self):
        self.log: list[str] = []

    def send(self, cmd: str):
        self.log.append(cmd)

    def run_script(self, script_name: str):
        self.log.append(f"RUN:{script_name}")


# ---------------------------------------------------------------------------
# Defaults
# ---------------------------------------------------------------------------

DEFAULT_BUTTON_MAP = {
    0: "next_world",
    1: "prev_world",
    2: "add_water",
    3: "reduce_water",
    4: "cycle_faster",
    5: "cycle_slower",
    6: "wave_burst",
}

DEFAULT_PARAMS = {
    "water_step":  0.5,
    "cycle_min":   2.0,
    "cycle_max":   30.0,
    "cycle_step":  4.0,
}

JS_DEVICE = "/dev/input/js0"
RECONNECT_INTERVAL = 2.0  # seconds between open retries


# ---------------------------------------------------------------------------
# Daemon core
# ---------------------------------------------------------------------------

class ArcadeDaemon:
    def __init__(self, sender, button_map: dict, params: dict):
        self._sender = sender
        # button_map keys may be strings (from JSON) — normalise to int
        self._button_map: dict[int, str] = {int(k): v for k, v in button_map.items()}
        self._params = params

        # Color-cycle state
        self._cycle_on = False
        self._cycle_speed = params["cycle_min"]

    # -----------------------------------------------------------------------
    # Public event entry points
    # -----------------------------------------------------------------------

    def handle_event(self, evt):
        """Process one decoded joydev event tuple (time, value, type, number)."""
        _time_ms, value, etype, number = evt

        # Ignore INIT events
        if etype & JS_EVENT_INIT:
            return

        if etype & JS_EVENT_BUTTON:
            if value == 1:  # press only
                action = self._button_map.get(number)
                if action:
                    self.dispatch(action)
                else:
                    log.debug("unmapped button %d", number)
        elif etype & JS_EVENT_AXIS:
            log.debug("axis %d = %d (ignored)", number, value)

    def dispatch(self, action: str):
        """Execute a named action."""
        p = self._params
        if action == "next_world":
            self._sender.run_script("next-world.sh")
        elif action == "prev_world":
            self._sender.run_script("previous-world.sh")
        elif action == "add_water":
            self._sender.send(f"addWater +{p['water_step']:.3g}")
        elif action == "reduce_water":
            self._sender.send(f"addWater -{p['water_step']:.3g}")
        elif action == "cycle_faster":
            self._cycle_speed_up()
        elif action == "cycle_slower":
            self._cycle_speed_down()
        elif action == "wave_burst":
            self._sender.send("waveBurst 1.0")
        else:
            log.warning("unknown action: %s", action)

    # -----------------------------------------------------------------------
    # Color-cycle helpers
    # -----------------------------------------------------------------------

    def _cycle_speed_up(self):
        p = self._params
        if not self._cycle_on:
            # First press: enable at minimum speed
            self._cycle_on = True
            self._cycle_speed = p["cycle_min"]
        else:
            new_speed = self._cycle_speed + p["cycle_step"]
            self._cycle_speed = min(new_speed, p["cycle_max"])
        self._sender.send(f"colorCycle 1 {self._cycle_speed:.3g}")

    def _cycle_speed_down(self):
        p = self._params
        if not self._cycle_on:
            log.debug("cycle_slower ignored — cycling already off")
            return
        new_speed = self._cycle_speed - p["cycle_step"]
        if new_speed < p["cycle_min"]:
            # Drop below minimum: disable
            self._cycle_on = False
            self._cycle_speed = p["cycle_min"]
            self._sender.send("colorCycle 0")
        else:
            self._cycle_speed = new_speed
            self._sender.send(f"colorCycle 1 {self._cycle_speed:.3g}")

    # -----------------------------------------------------------------------
    # Device read loop
    # -----------------------------------------------------------------------

    def run(self, device: str = JS_DEVICE):
        """Block forever, reading joydev events. Reconnects on unplug."""
        log.info("arcade-buttons daemon starting (device=%s)", device)
        buf = b""
        fd = None
        try:
            while True:
                # --- open / reconnect ---
                if fd is None:
                    fd = self._open_device(device)
                    if fd is None:
                        time.sleep(RECONNECT_INTERVAL)
                        continue
                    buf = b""

                # --- read bytes ---
                try:
                    chunk = os.read(fd, _EVENT_SIZE * 4)
                except OSError as exc:
                    log.warning("read error (%s), will reconnect: %s", device, exc)
                    try:
                        os.close(fd)
                    except OSError:
                        pass
                    fd = None
                    continue

                if not chunk:
                    # EOF — device disconnected
                    log.warning("EOF on %s, will reconnect", device)
                    try:
                        os.close(fd)
                    except OSError:
                        pass
                    fd = None
                    time.sleep(RECONNECT_INTERVAL)
                    continue

                buf += chunk
                while len(buf) >= _EVENT_SIZE:
                    self.handle_event(decode_event(buf[:_EVENT_SIZE]))
                    buf = buf[_EVENT_SIZE:]

        except KeyboardInterrupt:
            log.info("interrupted, exiting")
        finally:
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass

    @staticmethod
    def _open_device(device: str):
        """Try to open the joystick device; return fd or None on failure."""
        try:
            fd = os.open(device, os.O_RDONLY)
            log.info("opened %s", device)
            return fd
        except FileNotFoundError:
            log.info("waiting for %s...", device)
            return None
        except PermissionError as exc:
            log.error("permission denied on %s: %s", device, exc)
            return None
        except OSError as exc:
            log.warning("cannot open %s: %s", device, exc)
            return None


# ---------------------------------------------------------------------------
# Config loading
# ---------------------------------------------------------------------------

def load_config(bin_dir: str):
    """Load arcade-map.json if present; return (button_map, params)."""
    cfg_path = os.path.join(bin_dir, "arcade-map.json")
    if not os.path.isfile(cfg_path):
        log.info("no arcade-map.json found, using built-in defaults")
        return dict(DEFAULT_BUTTON_MAP), dict(DEFAULT_PARAMS)

    try:
        with open(cfg_path) as f:
            cfg = json.load(f)
        button_map = {int(k): v for k, v in cfg.get("buttons", {}).items()}
        params = dict(DEFAULT_PARAMS)
        params.update(cfg.get("params", {}))
        log.info("loaded config from %s", cfg_path)
        return button_map, params
    except (json.JSONDecodeError, OSError, ValueError) as exc:
        log.warning("cannot parse %s (%s), using defaults", cfg_path, exc)
        return dict(DEFAULT_BUTTON_MAP), dict(DEFAULT_PARAMS)


# ---------------------------------------------------------------------------
# Self-test
# ---------------------------------------------------------------------------

def _make_event(etype: int, number: int, value: int) -> bytes:
    """Pack one synthetic joydev event."""
    return struct.pack(_EVENT_FMT, 0, value, etype, number)


def run_selftest():
    """Feed synthetic events through ArcadeDaemon with a MockSender, assert outcomes."""
    print("=== arcade-buttons.py --selftest ===")
    failures = []

    mock = MockSender()
    params = dict(DEFAULT_PARAMS)
    bmap = dict(DEFAULT_BUTTON_MAP)
    daemon = ArcadeDaemon(mock, bmap, params)

    # Helper: parse one event tuple
    def ev(etype, number, value):
        buf = _make_event(etype, number, value)
        return decode_event(buf)

    def feed(etype, number, value):
        daemon.handle_event(ev(etype, number, value))

    BUTTON  = JS_EVENT_BUTTON
    AXIS    = JS_EVENT_AXIS
    INIT_B  = JS_EVENT_BUTTON | JS_EVENT_INIT

    # --- INIT events must be ignored ---
    before = len(mock.log)
    feed(INIT_B, 0, 1)   # button 0 press but INIT — must be ignored
    feed(INIT_B, 1, 1)
    assert len(mock.log) == before, "INIT events should produce no output"
    print("PASS  INIT events ignored")

    # --- Axis events must be ignored ---
    before = len(mock.log)
    feed(AXIS, 0, 32767)
    assert len(mock.log) == before, "AXIS events should produce no output"
    print("PASS  AXIS events ignored")

    # --- Button release (value==0) must be ignored ---
    before = len(mock.log)
    feed(BUTTON, 0, 0)   # release of button 0
    assert len(mock.log) == before, "button release should produce no output"
    print("PASS  button release ignored")

    # --- next_world (button 0) ---
    mock.log.clear()
    feed(BUTTON, 0, 1)
    assert mock.log == ["RUN:next-world.sh"], f"next_world fail: {mock.log}"
    print("PASS  next_world → RUN:next-world.sh")

    # --- prev_world (button 1) ---
    mock.log.clear()
    feed(BUTTON, 1, 1)
    assert mock.log == ["RUN:previous-world.sh"], f"prev_world fail: {mock.log}"
    print("PASS  prev_world → RUN:previous-world.sh")

    # --- add_water (button 2) ---
    mock.log.clear()
    feed(BUTTON, 2, 1)
    assert mock.log == ["addWater +0.5"], f"add_water fail: {mock.log}"
    print("PASS  add_water → addWater +0.5")

    # --- reduce_water (button 3) ---
    mock.log.clear()
    feed(BUTTON, 3, 1)
    assert mock.log == ["addWater -0.5"], f"reduce_water fail: {mock.log}"
    print("PASS  reduce_water → addWater -0.5")

    # --- wave_burst (button 6) ---
    mock.log.clear()
    feed(BUTTON, 6, 1)
    assert mock.log == ["waveBurst 1.0"], f"wave_burst fail: {mock.log}"
    print("PASS  wave_burst → waveBurst 1.0")

    # --- cycle_faster: first press enables at cycle_min ---
    mock.log.clear()
    daemon._cycle_on = False
    daemon._cycle_speed = params["cycle_min"]
    feed(BUTTON, 4, 1)
    assert mock.log == [f"colorCycle 1 {params['cycle_min']:.3g}"], \
        f"cycle_faster first press fail: {mock.log}"
    print(f"PASS  cycle_faster (first press) → colorCycle 1 {params['cycle_min']:.3g}")

    # --- cycle_faster: subsequent presses ramp speed ---
    mock.log.clear()
    feed(BUTTON, 4, 1)   # cycle_min + step = 6.0
    expected_speed = params["cycle_min"] + params["cycle_step"]  # 6.0
    assert mock.log == [f"colorCycle 1 {expected_speed:.3g}"], \
        f"cycle_faster ramp fail: {mock.log}"
    print(f"PASS  cycle_faster (ramp) → colorCycle 1 {expected_speed:.3g}")

    # --- cycle_faster: ramp up to cap ---
    # Drive to max
    mock.log.clear()
    speed = daemon._cycle_speed  # currently 6.0
    presses_to_cap = 0
    while speed + params["cycle_step"] <= params["cycle_max"]:
        speed += params["cycle_step"]
        presses_to_cap += 1

    for _ in range(presses_to_cap):
        feed(BUTTON, 4, 1)

    # One more press — should clamp at cycle_max
    mock.log.clear()
    feed(BUTTON, 4, 1)
    expected_cap = params["cycle_max"]
    assert mock.log == [f"colorCycle 1 {expected_cap:.3g}"], \
        f"cycle_faster cap fail (got {mock.log}, speed={daemon._cycle_speed})"
    assert daemon._cycle_speed == expected_cap, \
        f"speed not capped: {daemon._cycle_speed}"
    print(f"PASS  cycle_faster cap at cycle_max={expected_cap:.3g}")

    # --- cycle_slower: decrease speed ---
    mock.log.clear()
    # Currently at cycle_max (30). Step down once → 30-4=26
    feed(BUTTON, 5, 1)
    expected_down = params["cycle_max"] - params["cycle_step"]  # 26.0
    assert mock.log == [f"colorCycle 1 {expected_down:.3g}"], \
        f"cycle_slower down fail: {mock.log}"
    print(f"PASS  cycle_slower → colorCycle 1 {expected_down:.3g}")

    # --- cycle_slower: ramp down to floor → colorCycle 0 ---
    # Drive down until one step would go below cycle_min
    while daemon._cycle_speed - params["cycle_step"] >= params["cycle_min"]:
        feed(BUTTON, 5, 1)

    mock.log.clear()
    # This press drops below cycle_min → disable
    feed(BUTTON, 5, 1)
    assert mock.log == ["colorCycle 0"], \
        f"cycle_slower floor disable fail: {mock.log}"
    assert not daemon._cycle_on, "cycle_on should be False after hitting floor"
    print("PASS  cycle_slower floor → colorCycle 0")

    # --- cycle_slower when already off: no output ---
    mock.log.clear()
    feed(BUTTON, 5, 1)
    assert mock.log == [], f"cycle_slower when off should do nothing: {mock.log}"
    print("PASS  cycle_slower when off → no output")

    # --- unmapped button: no crash ---
    mock.log.clear()
    feed(BUTTON, 99, 1)
    assert mock.log == [], f"unmapped button should produce no output: {mock.log}"
    print("PASS  unmapped button → no output (no crash)")

    # --- Summary ---
    print()
    if failures:
        for f in failures:
            print(f"FAIL  {f}")
        print(f"\nResult: {len(failures)} FAILURE(S)")
        sys.exit(1)
    else:
        print(f"All tests PASSED.")


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(
        prog="arcade-buttons.py",
        description="Arcade button daemon for SARndbox (DragonRise joydev).",
    )
    parser.add_argument(
        "--selftest",
        action="store_true",
        help="Run built-in self-test with mock sender (no hardware required).",
    )
    args = parser.parse_args()

    if args.selftest:
        run_selftest()
        return

    bin_dir = os.path.dirname(os.path.abspath(__file__))
    button_map, params = load_config(bin_dir)
    sender = Sender(bin_dir)
    daemon = ArcadeDaemon(sender, button_map, params)
    daemon.run(JS_DEVICE)


if __name__ == "__main__":
    main()
