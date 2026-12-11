# Synthetic Kinect stream — run/test SARndbox with no hardware

`synth-kinect` generates a fully synthetic Kinect 3D-video stream (a
`.color` + `.depth` pair in the exact `Kinect::FrameSaver` format) so
SARndbox can run **without a physical Kinect and without calibration**.

The generator uses a straight-down depth camera over a sandbox and can emit
several scenes. The run-script default is `maui`: one island modelled on
Maui. West Maui's cut-up older volcano joins Haleakala across a low isthmus
(Kahului Bay north, Maalaea Bay south). Haleakala has a crest round its summit
crater, rift ridges toward Hana and La Perouse, and gulches on its wet north-east
side. Molokini lies offshore. The sea is shallow to the west and deep to the
north-east, inside a +14 cm perimeter ridge. Dry sand stands at about 30-35
degrees (angle of repose, typically ~34), so the generator holds every slope to
30 degrees and refuses to write a stream that breaks that. `natural` is an alias
for `maui`. `maui2` is a looser, more dramatic Maui: deep radial valleys on
West Maui, Haleakala (+11 cm) with its summit crater and gaps, Kahoolawe and the
Molokini crescent; its slopes are steeper than real sand holds. `islands` is the
older scene with three identical +13 cm islands. Set `SYNTH_SCENE=maui2`, `islands`, `ramp`, `abyss`, or `islandmorph` to use another scene. Streams run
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
tools/run-synth.sh                 # generate a 60s Maui stream (if missing or out of date) + launch, windowed
tools/run-synth.sh regen 120       # force a fresh 120s Maui stream, then launch
SYNTH_SCENE=abyss tools/run-synth.sh regen 120
```
It launches `SARndbox -f tools/synth-maui -uhm -cp bin/pipe.fifo` by
default (windowed — no projector calibration needed; Esc quits, F11 toggles
fullscreen). If `VGA-1` is present, `run-synth.sh` pins the window there;
override with `SANDBOX_OUTPUT=<xrandr-name>`.

## Run (manual)
```
tools/synth-kinect 120 tools/synth-maui maui
cp tools/synth-maui-boxlayout.txt etc/BoxLayout.txt
./bin/SARndbox -f tools/synth-maui -uhm -cp bin/pipe.fifo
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
