# Synthetic Kinect stream — run/test SARndbox with no hardware

`synth-kinect` generates a fully synthetic Kinect 3D-video stream (a
`.color` + `.depth` pair in the exact `Kinect::FrameSaver` format) so
SARndbox can run **without a physical Kinect and without calibration**.

The scene is a straight-down depth camera over a sandbox: **a central hill
that declines smoothly to 0 elevation at the box edges**, streamed at 30 fps
with mild per-pixel sensor noise (a real stream, not a static frame). The
generator also emits a matching `BoxLayout.txt` so the geometry is
self-consistent.

## Build
```
cd ~/src/arsandbox-5.1
g++ -O2 -o tools/synth-kinect tools/synth-kinect.cpp \
  $(pkg-config --cflags Vrui) -I/usr/local/include/Kinect-5.1 \
  $(pkg-config --libs Vrui) -L/usr/local/lib/x86_64-linux-gnu/Vrui-14.1 -lKinect -lVideo
```

## Run (easiest)
```
tools/run-synth.sh            # generate a 60s stream (if missing) + launch, windowed
tools/run-synth.sh regen 120  # force a fresh 120s stream, then launch
```
It launches `SARndbox -f tools/synth -uhm -cp bin/pipe.fifo` (windowed — no
projector calibration needed; Esc quits, F11 toggles fullscreen).

## Run (manual)
```
tools/synth-kinect 120 tools/synth          # 120s -> tools/synth.color/.depth (+ -boxlayout.txt)
cp tools/synth-boxlayout.txt etc/BoxLayout.txt
./bin/SARndbox -f tools/synth -uhm -cp bin/pipe.fifo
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
Fistbump proper (two hands) can't be exercised from this static-hill stream —
use `waveBurst` to test the energy-wave rendering, or synthesize a stream with
moving blobs later.

## Notes
- The generated `.color`/`.depth`/`-boxlayout.txt` and the `synth-kinect`
  binary are gitignored (the depth stream is large: ~1.5 MB/s).
- Color uses the raw (non-Theora) path: `streamHeaderSize=0`, so the reader
  synthesizes gray from a per-frame timestamp only — no color pixels are
  written. SARndbox ignores color for the sandbox.
- Geometry: camera 100 cm above a flat sandbox; hill peak +25 cm at center,
  0 at the frame's half-height radius. Depth encoded as tenths of a mm; the
  affine depth projection + BoxLayout base plane (`z=-100`) are kept in sync
  by the generator. Edit the `static const` constants at the top of
  `synth-kinect.cpp` to change the hill or box size.
