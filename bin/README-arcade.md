# Arcade Button Control — Setup Guide

Physical arcade buttons wired to a DragonRise USB encoder (appears as
`/dev/input/js0`) control the AR Sandbox via the SARndbox control pipe.

---

## Step 1 — Map buttons (point and click)

Plug in the DragonRise encoder, then on the exhibit's desktop run:

```bash
cd ~/src/arsandbox-shadertoy
python3 bin/arcade-mapper.py
```

1. Press a physical button. Its row lights green while held (a button that
   does nothing yet gets a new row).
2. Pick what it does from the list next to it, or `(does nothing)` to unmap it.
3. Click **Save**.

Save rewrites only the `buttons` section of `bin/arcade-map.json` (params,
keys and steering are kept). A running `arcade-buttons.py` notices the change
within a second, so you don't need to restart it. While you map, the old
mapping still fires in the sandbox if the daemon is running.

The action list comes from `ACTIONS` in `bin/arcade-buttons.py`; a new
action goes there and in `dispatch()` (the selftest checks they agree).

---

## Step 2 — Hand-editing (optional)

`bin/capture-buttons.py` still prints raw `BUTTON n pressed` lines, and
`bin/arcade-map.json` can be edited by hand. The daemon reloads its
`buttons` section on save; changes to other sections need a restart.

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
python3 bin/arcade-mapper.py --selftest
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

(Removed 2026-07-10 at user request — see git history for the freeze/kinect-detecting version.)
