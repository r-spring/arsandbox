# Arcade Button Control — Setup Guide

Physical arcade buttons wired to a DragonRise USB encoder (appears as
`/dev/input/js0`) control the AR Sandbox via the SARndbox control pipe.

---

## Step 1 — Discover button numbers

Plug in the DragonRise encoder, then run:

```bash
cd ~/src/arsandbox-5.1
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

Open `bin/arcade-map.json` and replace the placeholder numbers (0–6) with
the real button numbers you recorded:

```json
{
  "buttons": {
    "3":  "next_world",
    "7":  "prev_world",
    "0":  "add_water",
    "1":  "reduce_water",
    "4":  "cycle_faster",
    "5":  "cycle_slower",
    "2":  "wave_burst"
  },
  "params": {
    "water_step": 0.5,
    "cycle_min":  2.0,
    "cycle_max":  30.0,
    "cycle_step": 4.0
  }
}
```

Multiple buttons can share the same action; each button number may only
appear once as a key.

---

## Step 3 — Run the daemon

SARndbox must already be running with `-cp bin/pipe.fifo` so the FIFO exists:

```bash
LD_LIBRARY_PATH=/usr/local/lib DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/1000 \
  XAUTHORITY="$(ls /run/user/1000/.mutter-Xwaylandauth.* | head -1)" \
  ~/src/arsandbox-5.1/bin/SARndbox -uhm -cp bin/pipe.fifo &
```

Then start the button daemon:

```bash
cd ~/src/arsandbox-5.1
nohup python3 bin/arcade-buttons.py >> /tmp/arcade-buttons.log 2>&1 &
```

The daemon reconnects automatically if the encoder is unplugged and
re-plugged; it never exits on its own.

---

## The 7 button actions

| Action         | Effect                                                                 |
|----------------|------------------------------------------------------------------------|
| `next_world`   | Advance to the next world preset (wraps around)                       |
| `prev_world`   | Go back to the previous world preset (wraps around)                   |
| `add_water`    | Raise the water level (`addWater +0.5` per press)                     |
| `reduce_water` | Lower the water level (`addWater -0.5` per press)                     |
| `cycle_faster` | Enable color-cycling (first press) or increase speed each press        |
| `cycle_slower` | Decrease color-cycle speed; one step below minimum disables it entirely|
| `wave_burst`   | Fire a sonar-ping energy wave (`waveBurst 1.0`)                       |

**Tunables** in `arcade-map.json → params`

| Key          | Default | Meaning                                    |
|--------------|---------|--------------------------------------------|
| `water_step` | 0.5     | `addWater` delta per press                 |
| `cycle_min`  | 2.0     | Minimum color-cycle speed (enables here)   |
| `cycle_max`  | 30.0    | Maximum color-cycle speed (cap)            |
| `cycle_step` | 4.0     | Speed increment/decrement per press        |

---

## Optional — launch at user login (systemd user unit)

Create `~/.config/systemd/user/arcade-buttons.service`:

```ini
[Unit]
Description=AR Sandbox arcade button daemon
After=graphical-session.target

[Service]
ExecStart=/usr/bin/python3 ~/src/arsandbox-5.1/bin/arcade-buttons.py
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
