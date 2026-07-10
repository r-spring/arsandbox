# Arcade Button Control — Setup Guide

Physical arcade buttons wired to a DragonRise USB encoder (appears as
`/dev/input/js0`) control the AR Sandbox via the SARndbox control pipe.

---

## Step 1 — Discover button numbers

Plug in the DragonRise encoder, then run:

```bash
cd ~/src/arsandbox-shadertoy
python3 bin/capture-buttons.py
```

Press each physical button one at a time. The script prints:

```
BUTTON 3 pressed
BUTTON 3 released
```

Note which physical button maps to which number.  Press **Ctrl-C** when done.

---

## Step 2 — Edit arcade-map.json

The exhibit map is curated as:

```json
{
  "buttons": {
    "0": "next_world",
    "1": "toy_cycle",
    "2": "add_water",
    "3": "drain_water",
    "4": "ecosystem_cycle",
    "5": "wave_burst",
    "6": "color_cycle_toggle"
  },
  "params": {
    "water_step": 0.5,
    "drain_step": 2.0,
    "cycle_min": 2.0,
    "cycle_max": 30.0,
    "cycle_step": 4.0,
    "toy_list": ["Template", "ContourFlow", "HexCrystal", "WarpMarble", "OrbitTrap"],
    "toy_opacity": 0.65,
    "cycle_toggle_amount": 10,
    "cycle_toggle_speed": 30,
    "ecosystem_presets": [
      {"name": "off", "sense": 0, "graze": 0, "feed": 0},
      {"name": "predation", "sense": 1.5, "graze": 0.06, "feed": 0},
      {"name": "aggressive", "sense": 3.0, "graze": 0.12, "feed": 0},
      {"name": "mutualism", "sense": 1.0, "graze": 0.0, "feed": 0.01}
    ]
  }
}
```

Each button number may only appear once as a key.

---

## Step 3 — Run the daemon

SARndbox must already be running with `-cp bin/pipe.fifo` so the FIFO exists:

```bash
LD_LIBRARY_PATH=/usr/local/lib DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/1000 \
  XAUTHORITY="$(ls /run/user/1000/.mutter-Xwaylandauth.* | head -1)" \
  ~/src/arsandbox-shadertoy/bin/SARndbox -uhm -cp bin/pipe.fifo &
```

Then start the button daemon:

```bash
cd ~/src/arsandbox-shadertoy
nohup python3 bin/arcade-buttons.py >> /tmp/arcade-buttons.log 2>&1 &
```

The daemon reconnects automatically if the encoder is unplugged and
re-plugged; it never exits on its own.

---

## Keyboard mode

To run without the USB encoder, start the daemon from a controlling terminal:

```bash
cd ~/src/arsandbox-shadertoy
python3 bin/arcade-buttons.py --keyboard
```

Keyboard mode skips `/dev/input/js0`, reads single keypresses from the terminal,
and exits cleanly on `q`. It uses the same action handlers, params, toy state,
water behavior, and world scripts as button mode.

Default keys:

| Key | Action               |
|-----|----------------------|
| `1` | `next_world`         |
| `2` | `toy_cycle`          |
| `3` | `add_water`          |
| `4` | `drain_water`        |
| `5` | `ecosystem_cycle`    |
| `6` | `wave_burst`         |
| `7` | `color_cycle_toggle` |
| `w` | `wave_burst`         |
| `t` | `toy_cycle`          |
| `c` | `color_cycle_toggle` |

---

## Button actions

| Action                 | Effect                                                                  |
|------------------------|-------------------------------------------------------------------------|
| `next_world`           | Advance to the next world preset (wraps around)                         |
| `prev_world`           | Go back to the previous world preset (wraps around)                     |
| `add_water`            | Raise the water level while held (`addWater +0.5`, then `-0.5`)         |
| `reduce_water`         | Lower the water level while held (`addWater -0.5`, then `+0.5`)         |
| `drain_water`          | Aggressively lower water while held (`addWater -2`, then `+2`)          |
| `cycle_faster`         | Enable color-cycling (first press) or increase speed each press         |
| `cycle_slower`         | Decrease color-cycle speed; one step below minimum disables it entirely |
| `wave_burst`           | Fire a sonar-ping energy wave (`waveBurst 1.0`)                         |
| `toy_cycle`            | Cycle the Shadertoy overlay from off through the configured toy list     |
| `color_cycle_toggle`   | Toggle palette color cycling on/off with one button                     |
| `ecosystem_cycle`      | Cycle physarum/reaction coupling presets                                |

**Tunables** in `arcade-map.json → params`

| Key                   | Default                                                     | Meaning                                      |
|-----------------------|-------------------------------------------------------------|----------------------------------------------|
| `water_step`          | 0.5                                                         | `addWater` delta per press/release           |
| `drain_step`          | 2.0                                                         | Positive drain delta; sent negative on press |
| `cycle_min`           | 2.0                                                         | Minimum color-cycle speed (enables here)     |
| `cycle_max`           | 30.0                                                        | Maximum color-cycle speed (cap)              |
| `cycle_step`          | 4.0                                                         | Speed increment/decrement per press          |
| `toy_list`            | Template, ContourFlow, HexCrystal, WarpMarble, OrbitTrap    | Shader names used by `toy_cycle`             |
| `toy_opacity`         | 0.65                                                        | Overlay opacity sent when entering toy mode  |
| `cycle_toggle_amount` | 10                                                          | Amount sent by `color_cycle_toggle` on       |
| `cycle_toggle_speed`  | 30                                                          | Speed sent by `color_cycle_toggle` on        |
| `ecosystem_presets`   | off, predation, aggressive, mutualism                       | Presets sent by `ecosystem_cycle`            |

---

## Optional — launch at user login (systemd user unit)

Create `~/.config/systemd/user/arcade-buttons.service`:

```ini
[Unit]
Description=AR Sandbox arcade button daemon
After=graphical-session.target

[Service]
ExecStart=/usr/bin/python3 ~/src/arsandbox-shadertoy/bin/arcade-buttons.py
Restart=on-failure
RestartSec=5
StandardOutput=journal
StandardError=journal

[Install]
WantedBy=default.target
```

Enable and start:

```bash
systemctl --user daemon-reload
systemctl --user enable --now arcade-buttons.service
journalctl --user -u arcade-buttons.service -f   # view logs
```

---

## Self-test (no hardware required)

```bash
python3 bin/arcade-buttons.py --selftest
```

Feeds synthetic events through the daemon with a mock sender and prints
PASS/FAIL for every action including color-cycle ramp-up cap and ramp-down
floor behaviour.

---

## Exhibit rotation

`bin/next-world.sh` reads `etc/worlds.list`, resolves relative entries from the
repo root, and advances through this curated rotation:

1. `bin/vanilla-default.sh`
2. `bin/abyss.sh`
3. `bin/alist-1-mercury-default.sh`
4. `bin/coral-lagoon.sh`
5. `bin/lava-world.sh`
6. `bin/bioluminescence.sh`
7. `bin/arctic-crystal-world.sh`
8. `bin/twilight-zone.sh`

---

## Watchdog

`bin/sandbox-watchdog.sh` owns the SARndbox app lifecycle and restarts it when
the process exits or stops answering the control pipe. Start it from the repo
root:

```bash
cd ~/src/arsandbox-shadertoy
nohup bin/sandbox-watchdog.sh &
```

To restore a known exhibit world after each relaunch:

```bash
cd ~/src/arsandbox-shadertoy
RESTORE_SCRIPT=bin/alist-1-mercury-default.sh nohup bin/sandbox-watchdog.sh &
```

The active liveness probe writes the unknown command `watchdogPing <epoch>` to
`bin/pipe.fifo` with a non-blocking FIFO open, then waits for SARndbox to print
`Unrecognized control pipe command watchdogPing` in the app log. If the watchdog
adopts an already-running SARndbox and cannot find its stdout log, it falls back
to process-existence plus `/proc/<pid>/status` and `/proc/<pid>/wchan` checks.

Freeze test:

```bash
kill -STOP $(pgrep -x SARndbox)
# The watchdog should restart SARndbox within about 40 seconds.
pgrep -x SARndbox
bin/sandbox-watchdog.sh --status
```

Optional systemd user unit, mirroring the arcade button daemon style:

```ini
[Unit]
Description=AR Sandbox SARndbox watchdog
After=graphical-session.target

[Service]
WorkingDirectory=~/src/arsandbox-shadertoy
Environment=RESTORE_SCRIPT=bin/alist-1-mercury-default.sh
ExecStart=~/src/arsandbox-shadertoy/bin/sandbox-watchdog.sh
Restart=on-failure
RestartSec=5
StandardOutput=journal
StandardError=journal

[Install]
WantedBy=default.target
```

Enable and start:

```bash
systemctl --user daemon-reload
systemctl --user enable --now sandbox-watchdog.service
journalctl --user -u sandbox-watchdog.service -f
```
