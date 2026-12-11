#!/usr/bin/env python3
"""
arcade-buttons.py — DragonRise USB joystick → SARndbox control-pipe daemon.

Maps physical arcade buttons (joydev /dev/input/js0) to sandbox actions:
  next_world, prev_world, add_water, reduce_water, drain_water,
  cycle_faster, cycle_slower, wave_burst,
  toy_cycle, color_cycle_toggle, ecosystem_cycle,
  reset, crust_disturb, physarum_preset, add_water_gentle

Usage:
  arcade-buttons.py [--keyboard] [--selftest] [--help]

  Normal mode: connects to /dev/input/js0, runs until killed (Ctrl-C or SIGTERM).
  --keyboard:  reads single keypresses from the controlling terminal; q exits.
  --selftest:  runs with a mock sender (no hardware, no FIFO), prints PASS/FAIL.
"""

import argparse
import json
import logging
import os
import select
import struct
import subprocess
import sys
import termios
import time
import tty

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

# Every action dispatch() handles, with the wording arcade-mapper.py shows.
# Add a new action here as well as in dispatch(); the selftest checks both agree.
ACTIONS = {
    "next_world":         "Next world",
    "prev_world":         "Previous world",
    "add_water":          "Rain water (while held)",
    "add_water_gentle":   "Gentle rain (while held)",
    "reduce_water":       "Lower water (while held)",
    "drain_water":        "Drain water fast (while held)",
    "wave_burst":         "Sonar wave burst",
    "toy_next":           "Next shader overlay",
    "toy_off":            "Shader overlay off",
    "toy_cycle":          "Shader overlay: next, then off",
    "color_cycle_toggle": "Colour cycling on/off",
    "cycle_faster":       "Colour cycling faster",
    "cycle_slower":       "Colour cycling slower, then off",
    "ecosystem_cycle":    "Next slime/reaction ecosystem preset",
    "reaction_cycle":     "Reaction layer: on, invert, reseed, off",
    "physarum_preset":    "Next slime preset",
    "crust_disturb":      "Set crust disturb threshold",
    "reset":              "Reset world overlays",
}

DEFAULT_BUTTON_MAP = {
    0: "next_world",
    1: "toy_cycle",
    2: "add_water",
    3: "drain_water",
    4: "ecosystem_cycle",
    5: "wave_burst",
    6: "color_cycle_toggle",
    7: "reset",
    8: "crust_disturb",
    9: "physarum_preset",
    10: "add_water_gentle",
}

DEFAULT_KEY_MAP = {
    "1": "next_world",
    "2": "toy_cycle",
    "3": "add_water",
    "4": "drain_water",
    "5": "ecosystem_cycle",
    "6": "wave_burst",
    "7": "color_cycle_toggle",
    "w": "wave_burst",
    "t": "toy_cycle",
    "c": "color_cycle_toggle",
    "r": "reset",
    "g": "add_water_gentle",
    "d": "crust_disturb",
    "p": "physarum_preset",
}

DEFAULT_PARAMS = {
    "water_step":  0.5,
    "drain_step":  2.0,
    "crust_disturb": 0.3,
    "cycle_min":   2.0,
    "cycle_max":   30.0,
    "cycle_step":  4.0,
    "toy_list":    ["Template", "ContourFlow", "HexCrystal", "WarpMarble", "OrbitTrap"],
    "toy_opacity": 0.65,
    "cycle_toggle_amount": 10,
    "cycle_toggle_speed":  30,
    "ecosystem_presets": [
        {"name": "off",        "sense": 0,   "graze": 0,    "feed": 0},
        {"name": "predation",  "sense": 1.5, "graze": 0.06, "feed": 0},
        {"name": "aggressive", "sense": 3.0, "graze": 0.12, "feed": 0},
        {"name": "mutualism",  "sense": 1.0, "graze": 0.0,  "feed": 0.01},
    ],
}

# Whale joystick steering: which axes drive the whale, deadzone, orientation.
# x_axis/y_axis are joydev axis numbers (DragonRise stick is normally 0=X, 1=Y).
# Flip invert_*/swap_xy if the whale moves the wrong way on the projector.
DEFAULT_STEER = {
    "enabled":       True,
    "x_axis":        0,
    "y_axis":        1,
    "deadzone":      0.22,     # fraction of full deflection below which the stick is idle
    "invert_x":      False,
    "invert_y":      False,
    "swap_xy":       False,
    "send_interval": 0.12,     # seconds between whaleControl re-sends while steering
    "axis_max":      32767.0,  # full-deflection raw value
}

JS_DEVICE = "/dev/input/js0"
RECONNECT_INTERVAL = 2.0  # seconds between open retries
RECONNECT_SETTLE = 1.0    # seconds after (re)connect during which all input is
                          # ignored — a browning-out encoder reconnects with
                          # garbage axis/button state and must not flood the pipe


# ---------------------------------------------------------------------------
# Daemon core
# ---------------------------------------------------------------------------

class ArcadeDaemon:
    def __init__(self, sender, button_map: dict, params: dict, steer: dict = None, key_map: dict = None,
                 config_path: str = None):
        self._sender = sender
        # Watched by maybe_reload() so arcade-mapper.py saves apply without a restart.
        self._config_path = config_path
        try:
            self._config_mtime = os.stat(config_path).st_mtime_ns if config_path else None
        except OSError:
            self._config_mtime = None
        # button_map keys may be strings (from JSON) — normalise to int
        self._button_map: dict[int, str] = {int(k): v for k, v in button_map.items()}
        self._key_map: dict[str, str] = dict(key_map or DEFAULT_KEY_MAP)
        self._params = dict(DEFAULT_PARAMS)
        if params:
            self._params.update(params)
        self._steer = dict(DEFAULT_STEER)
        if steer:
            self._steer.update(steer)

        # Color-cycle state
        self._cycle_on = False
        self._cycle_speed = self._params["cycle_min"]
        # color_cycle_toggle does not reconcile state with cycle_faster/cycle_slower.
        self._cycle_toggle_on = False

        # Shadertoy overlay state: -1 means off, otherwise index into toy_list.
        self._toy_index = -1

        # reaction_cycle button state: 0 off, 1 on, 2 inverted, 3 random-reseed.
        self._reaction_state = 0

        # Ecosystem preset state. Start at 0 ("off" = the app's actual startup
        # state) so the FIRST press engages presets[1] (predation) instead of
        # re-sending "off".
        self._ecosystem_index = 0

        # Joystick steering state
        self._axis: dict[int, int] = {}   # axis number -> latest raw value
        self._last_steer_send = 0.0
        self._steering = False            # currently commanding the whale?
        self._settle_until = 0.0          # ignore input until this time after a (re)connect

        # Spring-loaded faucet state: button numbers currently held that opened
        # global-water flow, so their release can cancel exactly what they added.
        self._water_held: set = set()

    # -----------------------------------------------------------------------
    # Public event entry points
    # -----------------------------------------------------------------------

    def handle_event(self, evt):
        """Process one decoded joydev event tuple (time, value, type, number)."""
        _time_ms, value, etype, number = evt

        if etype & JS_EVENT_AXIS:
            # Record axis position (including INIT events, which report the rest
            # position on connect); steering is emitted from poll_steer, not here.
            self._axis[number] = value
            return

        # Ignore INIT button events (connect-time state, not a real press)
        if etype & JS_EVENT_INIT:
            return

        # Settle window after a (re)connect: a flapping/browning-out encoder
        # reports phantom presses on enumeration — drop them.
        if time.monotonic() < self._settle_until:
            log.debug("settle window: dropped button %d", number)
            return

        if etype & JS_EVENT_BUTTON:
            action = self._button_map.get(number)
            if action is None:
                if value == 1:
                    log.debug("unmapped button %d", number)
                return
            # Press (value==1) fires every action. Release (value==0) matters
            # only for the spring-loaded faucet actions, which cancel on release
            # so global water stops when the button is let go.
            if value == 1:
                self.dispatch(action, number=number, pressed=True)
            elif value == 0:
                self.dispatch(action, number=number, pressed=False)

    def handle_key(self, key: str):
        """Process one keyboard character from the controlling terminal."""
        action = self._key_map.get(key)
        if action is None:
            log.debug("unmapped key %r", key)
            return

        self.dispatch(action, number=key, pressed=True)
        if action in ("add_water", "reduce_water", "drain_water", "add_water_gentle"):
            self.dispatch(action, number=key, pressed=False)

    def dispatch(self, action: str, number: int = None, pressed: bool = True):
        """Execute a named action. `pressed` is True on button-down, False on
        button-up; only the spring-loaded faucet actions act on release."""
        p = self._params
        # Spring-loaded faucet: press opens the global-water flow, release
        # cancels exactly what the press added, mirroring the stock
        # GlobalWaterTool (hold to fill, let go to stop). This replaces the old
        # ratchet, where each press latched the addWater rate up with no off.
        if action in ("add_water", "reduce_water", "drain_water", "add_water_gentle"):
            step = self._water_step_for(action)
            cmd = "addWaterGentle" if action == "add_water_gentle" else "addWater"
            add_action = action in ("add_water", "add_water_gentle")
            opening = "+" if add_action else "-"
            closing = "-" if add_action else "+"
            if pressed:
                self._water_held.add(number)
                self._sender.send(f"{cmd} {opening}{step}")
            elif number in self._water_held:
                # Only cancel a press we actually saw, so a stray release (e.g.
                # a press dropped during the reconnect settle window) can't leak
                # an uncanceled drain/fill.
                self._water_held.discard(number)
                self._sender.send(f"{cmd} {closing}{step}")
            return

        # All other actions fire on press only.
        if not pressed:
            return
        if action == "next_world":
            self._sender.run_script("next-world.sh")
        elif action == "prev_world":
            self._sender.run_script("previous-world.sh")
        elif action == "cycle_faster":
            self._cycle_speed_up()
        elif action == "cycle_slower":
            self._cycle_speed_down()
        elif action == "wave_burst":
            self._sender.send("waveBurst 1.0")
        elif action == "toy_cycle":
            self._toy_cycle()
        elif action == "toy_next":
            self._sender.run_script("toy-next.sh")
        elif action == "toy_off":
            self._sender.run_script("toy-off.sh")
        elif action == "color_cycle_toggle":
            self._color_cycle_toggle()
        elif action == "ecosystem_cycle":
            self._sender.run_script("ecosystem-cycle.sh")
        elif action == "reset":
            self._sender.send("worldReset")
        elif action == "crust_disturb":
            self._sender.send(f"crustDisturb {p['crust_disturb']:.3g}")
        elif action == "physarum_preset":
            self._sender.send("physarumPreset")
        elif action == "reaction_cycle":
            self._sender.run_script("reaction-cycle.sh")
        else:
            log.warning("unknown action: %s", action)

    def _release_all_water(self):
        """Cancel every still-held faucet button and forget them. Called on
        (re)connect so a hold interrupted by a disconnect — whose physical
        release we'll never see — can't leave global water latched on."""
        for num in list(self._water_held):
            action = self._button_map.get(num)
            if action == "add_water":
                self._sender.send(f"addWater -{self._water_step_for(action)}")
            elif action in ("reduce_water", "drain_water"):
                self._sender.send(f"addWater +{self._water_step_for(action)}")
            elif action == "add_water_gentle":
                self._sender.send(f"addWaterGentle -{self._water_step_for(action)}")
        self._water_held.clear()

    def maybe_reload(self):
        """Pick up a changed "buttons" section of arcade-map.json (written by
        arcade-mapper.py). A file that cannot be read keeps the current map."""
        if not self._config_path:
            return
        try:
            mtime = os.stat(self._config_path).st_mtime_ns
        except OSError:
            return
        if mtime == self._config_mtime:
            return
        self._config_mtime = mtime
        try:
            with open(self._config_path) as f:
                buttons = {int(k): v for k, v in json.load(f).get("buttons", {}).items()}
        except (OSError, ValueError, AttributeError) as exc:
            log.warning("%s changed but cannot be read (%s); keeping current buttons",
                        self._config_path, exc)
            return
        if buttons != self._button_map:
            self._release_all_water()  # held faucets belong to the old map
            self._button_map = buttons
            log.info("reloaded button map: %s", buttons)

    def _water_step_for(self, action: str):
        key = "drain_step" if action == "drain_water" else "water_step"
        default = DEFAULT_PARAMS[key]
        try:
            return f"{abs(float(self._params.get(key, default))):.3g}"
        except (TypeError, ValueError):
            return f"{default:.3g}"

    def poll_steer(self, now: float):
        """Emit a whaleControl command from the current stick position, re-sent
        periodically while the stick is off-center so the whale stays in manual
        mode; silence when centered lets the whale revert to autonomous."""
        s = self._steer
        if not s.get("enabled", True):
            return
        # Silent during the post-(re)connect settle window (see RECONNECT_SETTLE):
        if now < self._settle_until:
            return
        amax = s.get("axis_max") or 32767.0
        rx = self._axis.get(int(s["x_axis"]), 0) / amax
        ry = self._axis.get(int(s["y_axis"]), 0) / amax
        if s.get("swap_xy"):
            rx, ry = ry, rx
        if s.get("invert_x"):
            rx = -rx
        if s.get("invert_y"):
            ry = -ry
        mag = (rx * rx + ry * ry) ** 0.5
        dz = s["deadzone"]
        if mag < dz:
            # Centered: stop sending; SARndbox times out -> whale goes autonomous.
            self._steering = False
            return
        # Rescale so the deadzone edge maps to 0 and full deflection to 1.
        scaled = min(1.0, (mag - dz) / (1.0 - dz)) if mag > 0.0 else 0.0
        dx = rx / mag * scaled
        dy = ry / mag * scaled
        self._steering = True
        if now - self._last_steer_send >= s["send_interval"]:
            self._sender.send(f"whaleControl {dx:.3f} {dy:.3f}")
            self._last_steer_send = now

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

    def _toy_cycle(self):
        p = self._params
        toy_list = p.get("toy_list") or DEFAULT_PARAMS["toy_list"]
        self._toy_index += 1
        if self._toy_index >= len(toy_list):
            self._toy_index = -1
            log.info("toy_cycle: off")
            self._sender.send("toy off")
            return

        name = toy_list[self._toy_index]
        log.info("toy_cycle: %s", name)
        if self._toy_index == 0:
            self._sender.send(f"toyOpacity {p.get('toy_opacity', DEFAULT_PARAMS['toy_opacity']):.3g}")
            self._sender.send(f"toyLoad {name}")
            self._sender.send("toy on")
        else:
            self._sender.send(f"toyLoad {name}")

    def _toy_next(self):
        """Cycle toys without the off stop (a dedicated toy_off button exists)."""
        p = self._params
        toy_list = p.get("toy_list") or DEFAULT_PARAMS["toy_list"]
        first = self._toy_index < 0
        self._toy_index = (self._toy_index + 1) % len(toy_list)
        name = toy_list[self._toy_index]
        log.info("toy_next: %s", name)
        if first:
            # Reset blend too: worlds like Mercury switch the layer to a
            # screen blend, which whites out every other toy if it sticks.
            # Mix (alpha) blending, not add: the max-bright palettes clip to
            # white under additive compositing (live finding 2026-07-11).
            self._sender.send("toyBlend mix")
            self._sender.send(f"toyOpacity {p.get('toy_opacity', DEFAULT_PARAMS['toy_opacity']):.3g}")
            self._sender.send(f"toyLoad {name}")
            self._sender.send("toy on")
        else:
            self._sender.send(f"toyLoad {name}")

    def _toy_off(self):
        self._toy_index = -1
        log.info("toy_off")
        self._sender.send("toy off")

    def _reaction_cycle(self):
        """Four-state reaction-diffusion button: on -> invert -> random -> off.
        World scripts also switch rd on/off underneath; each press just applies
        its state, so the cycle stays predictable for the operator."""
        self._reaction_state = (self._reaction_state + 1) % 4
        if self._reaction_state == 0:
            log.info("reaction_cycle: off")
            self._sender.send("rd off")
            self._sender.send("rdClear")
        elif self._reaction_state == 1:
            log.info("reaction_cycle: on")
            self._sender.send("rd on")
        elif self._reaction_state == 2:
            log.info("reaction_cycle: invert")
            self._sender.send("rdInvert")
        else:
            log.info("reaction_cycle: random")
            self._sender.send("rdRestart 10 0.03")

    def _color_cycle_toggle(self):
        p = self._params
        self._cycle_toggle_on = not self._cycle_toggle_on
        if self._cycle_toggle_on:
            amount = p.get("cycle_toggle_amount", DEFAULT_PARAMS["cycle_toggle_amount"])
            speed = p.get("cycle_toggle_speed", DEFAULT_PARAMS["cycle_toggle_speed"])
            self._sender.send(f"colorCycle {amount:.3g} {speed:.3g}")
        else:
            self._sender.send("colorCycle 0")

    def _ecosystem_cycle(self):
        p = self._params
        presets = p.get("ecosystem_presets") or DEFAULT_PARAMS["ecosystem_presets"]
        self._ecosystem_index = (self._ecosystem_index + 1) % len(presets)
        preset = presets[self._ecosystem_index]
        log.info("ecosystem_cycle: %s", preset.get("name", f"preset-{self._ecosystem_index}"))
        self._sender.send(f"physarumSense {preset.get('sense', 0):.3g}")
        self._sender.send(f"rdGraze {preset.get('graze', 0):.3g}")
        self._sender.send(f"rdTrailFeed {preset.get('feed', 0):.3g}")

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
                    # Fresh (re)connect: clear stale axis state (treat the stick
                    # as centered) and ignore all input briefly so a flapping
                    # encoder can never flood the pipe with garbage steering.
                    self._axis = {}
                    self._steering = False
                    self._release_all_water()  # don't leave water latched across a drop
                    self._settle_until = time.monotonic() + RECONNECT_SETTLE

                # --- wait for an event OR a steer tick (whichever first) ---
                try:
                    ready, _, _ = select.select([fd], [], [], self._steer["send_interval"])
                except OSError as exc:
                    log.warning("select error (%s), will reconnect: %s", device, exc)
                    try:
                        os.close(fd)
                    except OSError:
                        pass
                    fd = None
                    continue

                if ready:
                    try:
                        chunk = os.read(fd, _EVENT_SIZE * 8)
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

                # Emit steering from the current stick position (keeps manual
                # mode alive while the stick is held; silent when centered).
                self.poll_steer(time.monotonic())
                self.maybe_reload()

        except KeyboardInterrupt:
            log.info("interrupted, exiting")
        finally:
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass

    def run_keyboard(self):
        """Block forever, reading single keypresses from the controlling tty."""
        log.info("arcade-buttons daemon starting (keyboard mode)")
        print("Keyboard mode active. Press q to quit.")
        print("Active key map:")
        for key, action in sorted(self._key_map.items()):
            print(f"  {key!r} -> {action}")
        sys.stdout.flush()

        fd = os.open("/dev/tty", os.O_RDONLY)
        old_attrs = termios.tcgetattr(fd)
        new_attrs = termios.tcgetattr(fd)
        new_attrs[3] &= ~termios.ECHO
        try:
            termios.tcsetattr(fd, termios.TCSANOW, new_attrs)
            tty.setcbreak(fd)
            while True:
                key = os.read(fd, 1).decode(errors="ignore")
                if not key:
                    continue
                if key == "q":
                    log.info("keyboard quit, exiting")
                    return
                self.handle_key(key)
        except KeyboardInterrupt:
            log.info("interrupted, exiting")
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, old_attrs)
            os.close(fd)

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
    """Load arcade-map.json if present; return (button_map, params, steer, key_map)."""
    cfg_path = os.path.join(bin_dir, "arcade-map.json")
    if not os.path.isfile(cfg_path):
        log.info("no arcade-map.json found, using built-in defaults")
        return dict(DEFAULT_BUTTON_MAP), dict(DEFAULT_PARAMS), dict(DEFAULT_STEER), dict(DEFAULT_KEY_MAP)

    try:
        with open(cfg_path) as f:
            cfg = json.load(f)
        button_map = {int(k): v for k, v in cfg.get("buttons", {}).items()}
        params = dict(DEFAULT_PARAMS)
        params.update(cfg.get("params", {}))
        steer = dict(DEFAULT_STEER)
        steer.update(cfg.get("steer", {}))
        key_map = dict(cfg.get("keys", DEFAULT_KEY_MAP))
        log.info("loaded config from %s", cfg_path)
        return button_map, params, steer, key_map
    except (json.JSONDecodeError, OSError, ValueError) as exc:
        log.warning("cannot parse %s (%s), using defaults", cfg_path, exc)
        return dict(DEFAULT_BUTTON_MAP), dict(DEFAULT_PARAMS), dict(DEFAULT_STEER), dict(DEFAULT_KEY_MAP)


# ---------------------------------------------------------------------------
# Self-test
# ---------------------------------------------------------------------------

def _make_event(etype: int, number: int, value: int) -> bytes:
    """Pack one synthetic joydev event."""
    return struct.pack(_EVENT_FMT, 0, value, etype, number)


def run_selftest():
    """Feed synthetic events through ArcadeDaemon with a MockSender, assert outcomes."""
    import builtins

    pass_count = 0

    def report(*args, **kwargs):
        nonlocal pass_count
        if args and isinstance(args[0], str) and args[0].startswith("PASS  "):
            pass_count += 1
        builtins.print(*args, **kwargs)

    print = report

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

    # --- Axis events are recorded but emit nothing from handle_event ---
    before = len(mock.log)
    feed(AXIS, 0, 32767)
    assert len(mock.log) == before, "AXIS handle_event should not send directly"
    assert daemon._axis.get(0) == 32767, "AXIS value should be recorded"
    print("PASS  axis recorded, no direct send")

    # --- Steering: stick right -> whaleControl +x ---
    mock.log.clear()
    daemon._axis = {0: 32767, 1: 0}
    daemon._last_steer_send = -1e9
    daemon.poll_steer(0.0)
    assert len(mock.log) == 1 and mock.log[0].startswith("whaleControl "), \
        f"steer +X should send whaleControl: {mock.log}"
    _p = mock.log[0].split()
    _dx, _dy = float(_p[1]), float(_p[2])
    assert _dx > 0.5 and abs(_dy) < 0.01, f"steer +X wrong vector: {mock.log}"
    print(f"PASS  steer +X -> {mock.log[0]}")

    # --- Centered stick -> silence (whale reverts to autonomous) ---
    mock.log.clear()
    daemon._axis = {0: 0, 1: 0}
    daemon._last_steer_send = -1e9
    daemon.poll_steer(1.0)
    assert mock.log == [], f"centered stick should be silent: {mock.log}"
    print("PASS  centered stick -> no whaleControl (autonomous)")

    # --- Release of a non-faucet button (value==0) must be ignored ---
    before = len(mock.log)
    feed(BUTTON, 0, 0)   # release of button 0 (next_world) — press-only action
    assert len(mock.log) == before, "non-faucet button release should produce no output"
    print("PASS  non-faucet button release ignored")

    # --- next_world (button 0) ---
    mock.log.clear()
    feed(BUTTON, 0, 1)
    assert mock.log == ["RUN:next-world.sh"], f"next_world fail: {mock.log}"
    print("PASS  next_world → RUN:next-world.sh")

    # --- prev_world remains available as an action name ---
    mock.log.clear()
    daemon.dispatch("prev_world")
    assert mock.log == ["RUN:previous-world.sh"], f"prev_world fail: {mock.log}"
    print("PASS  prev_world → RUN:previous-world.sh")

    # --- toy_cycle (button 1): full wrap through defaults ---
    mock.log.clear()
    feed(BUTTON, 1, 1)
    feed(BUTTON, 1, 1)
    feed(BUTTON, 1, 1)
    feed(BUTTON, 1, 1)
    feed(BUTTON, 1, 1)
    feed(BUTTON, 1, 1)
    expected_toy = [
        "toyOpacity 0.65",
        "toyLoad Template",
        "toy on",
        "toyLoad ContourFlow",
        "toyLoad HexCrystal",
        "toyLoad WarpMarble",
        "toyLoad OrbitTrap",
        "toy off",
    ]
    assert mock.log == expected_toy, f"toy_cycle full wrap fail: {mock.log}"
    print("PASS  toy_cycle full wrap → opacity/load/on, loads, off")

    # --- add_water (button 2) ---
    mock.log.clear()
    feed(BUTTON, 2, 1)
    assert mock.log == ["addWater +0.5"], f"add_water fail: {mock.log}"
    print("PASS  add_water → addWater +0.5")

    # --- reduce_water remains available as an action name ---
    mock.log.clear()
    daemon.dispatch("reduce_water", number="reduce-test", pressed=True)
    assert mock.log == ["addWater -0.5"], f"reduce_water fail: {mock.log}"
    print("PASS  reduce_water → addWater -0.5")

    # --- drain_water (button 3) ---
    mock.log.clear()
    feed(BUTTON, 3, 1)
    assert mock.log == ["addWater -2"], f"drain_water fail: {mock.log}"
    print("PASS  drain_water → addWater -2")

    # --- drain_step is clamped positive before sending a negative drain ---
    clamp_mock = MockSender()
    clamp_daemon = ArcadeDaemon(clamp_mock, {3: "drain_water"}, {"drain_step": -3.25})
    clamp_daemon.handle_event(ev(BUTTON, 3, 1))
    assert clamp_mock.log == ["addWater -3.25"], f"drain_step clamp fail: {clamp_mock.log}"
    print("PASS  drain_water clamps drain_step positive → addWater -3.25")

    # --- add_water is spring-loaded: press opens flow, release cancels it ---
    mock.log.clear()
    feed(BUTTON, 2, 1)   # press: open flow
    feed(BUTTON, 2, 0)   # release: cancel exactly what the press added
    assert mock.log == ["addWater +0.5", "addWater -0.5"], \
        f"add_water press+release fail: {mock.log}"
    print("PASS  add_water hold → +0.5 on press, -0.5 on release (nets zero)")

    # --- reduce_water is spring-loaded too ---
    mock.log.clear()
    daemon.dispatch("reduce_water", number="reduce-hold", pressed=True)
    daemon.dispatch("reduce_water", number="reduce-hold", pressed=False)
    assert mock.log == ["addWater -0.5", "addWater +0.5"], \
        f"reduce_water press+release fail: {mock.log}"
    print("PASS  reduce_water hold → -0.5 on press, +0.5 on release (nets zero)")

    # --- drain_water is spring-loaded with drain_step ---
    mock.log.clear()
    feed(BUTTON, 3, 1)
    feed(BUTTON, 3, 0)
    assert mock.log == ["addWater -2", "addWater +2"], \
        f"drain_water press+release fail: {mock.log}"
    print("PASS  drain_water hold → -2 on press, +2 on release (drain rate stops)")

    # --- add_water_gentle is spring-loaded too ---
    mock.log.clear()
    feed(BUTTON, 10, 1)
    feed(BUTTON, 10, 0)
    assert mock.log == ["addWaterGentle +0.5", "addWaterGentle -0.5"], \
        f"add_water_gentle press+release fail: {mock.log}"
    print("PASS  add_water_gentle hold → +0.5 on press, -0.5 on release (nets zero)")

    # --- release with no matching press is silent (no stray drain/fill) ---
    mock.log.clear()
    feed(BUTTON, 2, 0)   # button 2 is not currently held
    assert mock.log == [], f"unheld water release should be silent: {mock.log}"
    print("PASS  water release with no held press → no output")

    # --- reconnect cancels a still-held faucet so it can't latch on ---
    mock.log.clear()
    feed(BUTTON, 2, 1)              # press and hold add_water
    assert mock.log == ["addWater +0.5"], f"held press fail: {mock.log}"
    mock.log.clear()
    daemon._release_all_water()    # simulate a disconnect while held
    assert mock.log == ["addWater -0.5"], f"reconnect should cancel held faucet: {mock.log}"
    assert daemon._water_held == set(), "held set should be empty after release_all"
    print("PASS  reconnect cancels held faucet → addWater -0.5")

    # --- wave_burst (button 5) ---
    # --- reconnect cancels a still-held gentle faucet too ---
    mock.log.clear()
    feed(BUTTON, 10, 1)             # press and hold add_water_gentle
    assert mock.log == ["addWaterGentle +0.5"], f"held gentle press fail: {mock.log}"
    mock.log.clear()
    daemon._release_all_water()    # simulate a disconnect while held
    assert mock.log == ["addWaterGentle -0.5"], \
        f"reconnect should cancel held gentle faucet: {mock.log}"
    assert daemon._water_held == set(), "held set should be empty after gentle release_all"
    print("PASS  reconnect cancels held gentle faucet → addWaterGentle -0.5")

    mock.log.clear()
    feed(BUTTON, 5, 1)
    assert mock.log == ["waveBurst 1.0"], f"wave_burst fail: {mock.log}"
    print("PASS  wave_burst → waveBurst 1.0")

    # --- reset (button 7) ---
    mock.log.clear()
    feed(BUTTON, 7, 1)
    assert mock.log == ["worldReset"], f"reset fail: {mock.log}"
    print("PASS  reset → worldReset")

    # --- crust_disturb (button 8) ---
    mock.log.clear()
    feed(BUTTON, 8, 1)
    assert mock.log == ["crustDisturb 0.3"], f"crust_disturb fail: {mock.log}"
    print("PASS  crust_disturb → crustDisturb 0.3")

    # --- physarum_preset (button 9) ---
    mock.log.clear()
    feed(BUTTON, 9, 1)
    assert mock.log == ["physarumPreset"], f"physarum_preset fail: {mock.log}"
    print("PASS  physarum_preset → physarumPreset")

    # --- cycle_faster: first press enables at cycle_min ---
    mock.log.clear()
    daemon._cycle_on = False
    daemon._cycle_speed = params["cycle_min"]
    daemon.dispatch("cycle_faster")
    assert mock.log == [f"colorCycle 1 {params['cycle_min']:.3g}"], \
        f"cycle_faster first press fail: {mock.log}"
    print(f"PASS  cycle_faster (first press) → colorCycle 1 {params['cycle_min']:.3g}")

    # --- cycle_faster: subsequent presses ramp speed ---
    mock.log.clear()
    daemon.dispatch("cycle_faster")   # cycle_min + step = 6.0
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
        daemon.dispatch("cycle_faster")

    # One more press — should clamp at cycle_max
    mock.log.clear()
    daemon.dispatch("cycle_faster")
    expected_cap = params["cycle_max"]
    assert mock.log == [f"colorCycle 1 {expected_cap:.3g}"], \
        f"cycle_faster cap fail (got {mock.log}, speed={daemon._cycle_speed})"
    assert daemon._cycle_speed == expected_cap, \
        f"speed not capped: {daemon._cycle_speed}"
    print(f"PASS  cycle_faster cap at cycle_max={expected_cap:.3g}")

    # --- cycle_slower: decrease speed ---
    mock.log.clear()
    # Currently at cycle_max (30). Step down once → 30-4=26
    daemon.dispatch("cycle_slower")
    expected_down = params["cycle_max"] - params["cycle_step"]  # 26.0
    assert mock.log == [f"colorCycle 1 {expected_down:.3g}"], \
        f"cycle_slower down fail: {mock.log}"
    print(f"PASS  cycle_slower → colorCycle 1 {expected_down:.3g}")

    # --- cycle_slower: ramp down to floor → colorCycle 0 ---
    # Drive down until one step would go below cycle_min
    while daemon._cycle_speed - params["cycle_step"] >= params["cycle_min"]:
        daemon.dispatch("cycle_slower")

    mock.log.clear()
    # This press drops below cycle_min → disable
    daemon.dispatch("cycle_slower")
    assert mock.log == ["colorCycle 0"], \
        f"cycle_slower floor disable fail: {mock.log}"
    assert not daemon._cycle_on, "cycle_on should be False after hitting floor"
    print("PASS  cycle_slower floor → colorCycle 0")

    # --- cycle_slower when already off: no output ---
    mock.log.clear()
    daemon.dispatch("cycle_slower")
    assert mock.log == [], f"cycle_slower when off should do nothing: {mock.log}"
    print("PASS  cycle_slower when off → no output")

    # --- color_cycle_toggle (button 6): on -> off -> on ---
    mock.log.clear()
    feed(BUTTON, 6, 1)
    feed(BUTTON, 6, 1)
    feed(BUTTON, 6, 1)
    assert mock.log == ["colorCycle 10 30", "colorCycle 0", "colorCycle 10 30"], \
        f"color_cycle_toggle fail: {mock.log}"
    print("PASS  color_cycle_toggle → colorCycle 10 30, 0, 10 30")

    # --- ecosystem_cycle (button 4): preset wrap and triplets ---
    mock.log.clear()
    feed(BUTTON, 4, 1)
    feed(BUTTON, 4, 1)
    feed(BUTTON, 4, 1)
    feed(BUTTON, 4, 1)
    feed(BUTTON, 4, 1)
    # Preset stepping lives in bin/ecosystem-cycle.sh (shared with the
    # in-window Vrui key); the daemon just runs it once per press:
    expected_eco = ["RUN:ecosystem-cycle.sh"] * 5
    assert mock.log == expected_eco, f"ecosystem_cycle wrap fail: {mock.log}"
    print("PASS  ecosystem_cycle → runs shared script per press")

    # --- missing/unknown params fall back to defaults ---
    fallback_mock = MockSender()
    fallback_daemon = ArcadeDaemon(
        fallback_mock,
        {1: "toy_cycle", 4: "color_cycle_toggle", 5: "ecosystem_cycle"},
        {"unused_param": "ignored"},
    )
    fallback_daemon.dispatch("toy_cycle")
    fallback_daemon.dispatch("color_cycle_toggle")
    fallback_daemon.dispatch("ecosystem_cycle")
    expected_fallback = [
        "toyOpacity 0.65",
        "toyLoad Template",
        "toy on",
        "colorCycle 10 30",
        "RUN:ecosystem-cycle.sh",
    ]
    assert fallback_mock.log == expected_fallback, \
        f"default param fallback fail: {fallback_mock.log}"
    print("PASS  missing/unknown params → built-in defaults")

    # --- keyboard dispatch: mapped key fires, unknown key is a no-op ---
    key_mock = MockSender()
    key_daemon = ArcadeDaemon(
        key_mock,
        bmap,
        params,
        key_map={"w": "wave_burst", "x": "toy_cycle"},
    )
    key_daemon.handle_key("w")
    assert key_mock.log == ["waveBurst 1.0"], f"mapped key dispatch fail: {key_mock.log}"
    key_mock.log.clear()
    key_daemon.handle_key("?")
    assert key_mock.log == [], f"unknown key should produce no output: {key_mock.log}"
    print("PASS  keyboard dispatch → mapped key fires, unknown key no-op")

    # --- unmapped button: no crash ---
    mock.log.clear()
    feed(BUTTON, 99, 1)
    assert mock.log == [], f"unmapped button should produce no output: {mock.log}"
    print("PASS  unmapped button → no output (no crash)")

    # --- reaction_cycle: state machine lives in bin/reaction-cycle.sh ---
    rc_mock = MockSender()
    rc_daemon = ArcadeDaemon(rc_mock, {"9": "reaction_cycle"}, params)
    rc_daemon._settle_until = 0.0
    for _ in range(2):
        rc_daemon.handle_event(ev(BUTTON, 9, 1))
        rc_daemon.handle_event(ev(BUTTON, 9, 0))
    expected_rc = ["RUN:reaction-cycle.sh"] * 2
    assert rc_mock.log == expected_rc, f"reaction_cycle dispatch fail: {rc_mock.log}"
    print("PASS  reaction_cycle → runs shared script per press")

    # --- ACTIONS (the mapper's list) and dispatch() agree ---
    unknown = []
    real_warning = log.warning
    log.warning = lambda msg, *a: (unknown.append(a[0]) if msg == "unknown action: %s"
                                   else real_warning(msg, *a))
    try:
        for name in ACTIONS:
            ArcadeDaemon(MockSender(), {}, params).dispatch(name, number=0, pressed=True)
    finally:
        log.warning = real_warning
    assert not unknown, f"ACTIONS lists names dispatch() does not handle: {unknown}"
    defaults = set(DEFAULT_BUTTON_MAP.values()) | set(DEFAULT_KEY_MAP.values())
    assert defaults <= set(ACTIONS), f"defaults missing from ACTIONS: {defaults - set(ACTIONS)}"
    print(f"PASS  all {len(ACTIONS)} ACTIONS dispatch; defaults all listed")

    # --- live reload of a saved arcade-map.json ---
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        cfg = os.path.join(tmp, "arcade-map.json")

        def write_cfg(text):
            with open(cfg, "w") as f:
                f.write(text)
            # force a new mtime: two writes can land in one timestamp tick
            t = os.stat(cfg).st_mtime_ns + 10**9 * (1 + len(text))
            os.utime(cfg, ns=(t, t))

        write_cfg(json.dumps({"buttons": {"3": "add_water"}}))
        rl_mock = MockSender()
        rl = ArcadeDaemon(rl_mock, {3: "add_water"}, params, config_path=cfg)
        rl.maybe_reload()
        assert rl._button_map == {3: "add_water"} and rl_mock.log == [], "unchanged file must not reload"
        rl.dispatch("add_water", number=3, pressed=True)   # faucet held across the reload
        rl_mock.log.clear()
        write_cfg(json.dumps({"buttons": {"3": "next_world", "12": "wave_burst"}}))
        rl.maybe_reload()
        assert rl._button_map == {3: "next_world", 12: "wave_burst"}, f"reload fail: {rl._button_map}"
        assert rl_mock.log == [f"addWater -{rl._water_step_for('add_water')}"], \
            f"held faucet must be released on reload: {rl_mock.log}"
        write_cfg("{half-written")
        rl.maybe_reload()
        assert rl._button_map == {3: "next_world", 12: "wave_burst"}, "bad file must keep current map"
    print("PASS  changed arcade-map.json reloads; held water released; bad file ignored")

    # --- Summary ---
    print()
    if failures:
        for f in failures:
            print(f"FAIL  {f}")
        print(f"\nResult: {pass_count} PASS, {len(failures)} FAIL")
        sys.exit(1)
    else:
        print(f"Result: {pass_count} PASS, 0 FAIL")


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
    parser.add_argument(
        "--keyboard",
        action="store_true",
        help="Read single keypresses from the controlling terminal instead of /dev/input/js0.",
    )
    args = parser.parse_args()

    if args.selftest:
        run_selftest()
        return

    bin_dir = os.path.dirname(os.path.abspath(__file__))
    button_map, params, steer, key_map = load_config(bin_dir)
    sender = Sender(bin_dir)
    daemon = ArcadeDaemon(sender, button_map, params, steer, key_map,
                          config_path=os.path.join(bin_dir, "arcade-map.json"))
    if args.keyboard:
        daemon.run_keyboard()
    else:
        daemon.run(JS_DEVICE)


if __name__ == "__main__":
    main()
