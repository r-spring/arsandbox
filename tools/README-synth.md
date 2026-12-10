# Synthetic Kinect stream — run/test SARndbox with no hardware

`synth-kinect` generates a fully synthetic Kinect 3D-video stream (a
`.color` + `.depth` pair in the exact `Kinect::FrameSaver` format) so
SARndbox can run **without a physical Kinect and without calibration**.

The generator uses a straight-down depth camera over a sandbox and can emit
several scenes. The run-script default is `natural`: three natural-looking
islands (peaks about +15, +12 and +9.5 cm, irregular coastlines, rough slopes,
a side summit and a small islet) in a -10 cm sea inside a +14 cm perimeter
ridge. `islands` is the older scene with three identical +13 cm islands. Set
`SYNTH_SCENE=islands`, `ramp`, `abyss`, or `islandmorph` to use another scene. Streams run
at 30 fps with mild per-pixel sensor noise, so they behave like real replay
data rather than a static frame. The generator also emits a matching
fake `BoxLayout.txt`: a centered 512x384 active crop inside the Kinect 512x424
depth frame, matching the 40x30 inch / 4:3 sandbox footprint.

## Build
```
cd ~/src/arsandbox-5.1
g++ -O2 -o tools/synth-kinect tools/synth-kinect.cpp \
  $(pkg-config --cflags Vrui) -I/usr/local/include/Kinect-5.1 \
  $(pkg-config --libs Vrui) -L/usr/local/lib/x86_64-linux-gnu/Vrui-14.1 -lKinect -lVideo
```

## Run (easiest)
```
tools/run-synth.sh                 # generate a 60s natural-islands stream (if missing) + launch, windowed
tools/run-synth.sh regen 120       # force a fresh 120s natural-islands stream, then launch
SYNTH_SCENE=abyss tools/run-synth.sh regen 120
```
It launches `SARndbox -f tools/synth-natural -uhm -cp bin/pipe.fifo` by
default (windowed — no projector calibration needed; Esc quits, F11 toggles
fullscreen). If `VGA-1` is present, `run-synth.sh` pins the window there;
override with `SANDBOX_OUTPUT=<xrandr-name>`.

## Run (manual)
```
tools/synth-kinect 120 tools/synth-natural natural
cp tools/synth-natural-boxlayout.txt etc/BoxLayout.txt
./bin/SARndbox -f tools/synth-natural -uhm -cp bin/pipe.fifo
```

## Test features through the control pipe
With it running (`-cp bin/pipe.fifo`):
```
bin/next-world.sh                              # cycle worlds
bin/alien-toxic-world.sh                       # jump to a world (colormap + water color + colorCycle)
printf 'colorCycle 1 15\n' > bin/pipe.fifo     # color animation on, speed 15
printf 'colorCycle 0\n'    > bin/pipe.fifo     # color animation off
printf 'waterColor 0.2 0.8 1.0\n' > bin/pipe.fifo
printf 'addWater 0.5\n'    > bin/pipe.fifo      # faucet (negative drains)
printf 'waveBurst 1.0\n'   > bin/pipe.fifo      # fire a fistbump energy wave from the center
```
Fistbump proper (two hands) can't be exercised from this static-terrain stream —
use `waveBurst` to test the energy-wave rendering, or synthesize a stream with
moving blobs later.

## Notes
- The generated `.color`/`.depth`/`-boxlayout.txt` and the `synth-kinect`
  binary are gitignored (the depth stream is large: ~1.5 MB/s).
- Color uses the raw (non-Theora) path: `streamHeaderSize=0`, so the reader
  synthesizes gray from a per-frame timestamp only — no color pixels are
  written. SARndbox ignores color for the sandbox.
- Geometry: camera 100 cm above the sandbox. Depth is encoded as tenths of a mm;
  the affine depth projection + BoxLayout base plane (`z=-100`) are kept in sync
  by the generator. Edit the scene constants in `synth-kinect.cpp` to change the
  slope, islands, ridge, floor, or box size.
