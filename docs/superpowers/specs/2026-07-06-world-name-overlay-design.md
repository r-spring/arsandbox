# World-name overlay + Default world + rotation fixes — design

Date: 2026-07-06. Target: the running build at `~/src/arsandbox-5.1`
(branch `feat/fistbump-energy-wave`).

## Goals

1. Fix the rotation inconsistency: `lava-world.sh` is in `etc/worlds.list` but not
   registered in `etc/worlds.catalog`, so `curate-worlds.sh` can't manage it by id.
2. Add **Neon** to the active rotation.
3. Add a new **Default** world as world #1: the stock SARndbox look
   (`HeightColorMap.cpt`, blue water, upstream default settings).
4. When a world is selected, project its **name in the top-right corner of the
   sandbox for 7 seconds**, letters ~1 inch high, cycling through several
   high-contrast fg/bg palettes so the text is readable over any colormap.

## Design

### Config / scripts (no C++)

- `etc/worlds.catalog`: add `default` (theme `classic`) and `lava-world` (theme
  `fantasy`) entries. Catalog is append-only by policy; `default` goes first since
  it is world #1 in the canonical rotation.
- New `bin/default-world.sh`, modeled on the other world scripts. It restores the
  stock look and — because worlds only override each other's knobs — explicitly
  resets everything any world script touches:
  `colorMap HeightColorMap.cpt`, `waterColor 0 0 1`, `waterReflectionColor 1 1 1`,
  `useContourLines on`, `contourLineSpacing 0.75`, `colorCycle 0`, `waterSpeed 1.0`,
  `rainStrength 0.25`, `waterAttenuation 0.9921875` (= 127/128 upstream default;
  today only lava-world sets attenuation and nothing resets it — this fixes that
  leak as a side effect).
- `etc/worlds.list` (and `worlds.list.bak`, the `reset` baseline): new canonical
  rotation of 9 — Default, Coral Lagoon, Kelp Forest, Twilight Zone,
  Bioluminescence, Hydrothermal Vents, The Abyss, Lava World, Neon. Old list saved
  to `worlds.list.prev`; cycle index reset to 0.
- `etc/playlists/all.playlist`: add `default` (first) and `lava-world`; update
  counts in comments and in `curate-worlds.sh` help text.
- Every world script gets a final `send "worldLabel <Label>"` using its catalog
  label, so the overlay fires no matter how the world is invoked (buttons, shell,
  curation). `next-world.sh` needs no change.

### C++ — `worldLabel` control-pipe command + overlay (Sandbox.h/.cpp)

- **Command**: `worldLabel <text...>` — joins remaining tokens with spaces, shows
  the overlay for 7.0 s. `worldLabel` with no arguments hides it. Parsed in the
  existing control-pipe chain in `Sandbox::frame()` (main thread, no locking).
- **Text rendering**: Vrui's `GLFont` + `GLLabel` (`HelveticaBoldUpright`, the
  high-res variant). One `GLLabel` member created in the constructor; `setString`
  per command. `GLLabel::draw()` bakes only glyph coverage into its texture and
  applies foreground (shader uniform) and background (vertex color) at draw time,
  so palette cycling costs nothing — no texture re-upload.
- **Size**: camera/world space is cm × the sandbox scale factor `sf`
  (`scale/100`, default 1.0). Font text height = `3.5*sf` world units so capital
  letters land ≈ 2.5 cm ≈ 1 inch physically (cap height ≈ 0.72 × font height).
- **Placement**: `boxTransform` (existing member) maps camera space →
  base-plane-local space (x along the long axis, z up). At startup we additionally
  store the box-local half-extents of the base rectangle. The label's origin is
  set to `(+xmax − margin − width, +ymax − margin − height, 0.5*sf)` in box-local
  coordinates — the top-right corner of the projected area, 2 cm margin. Drawing
  happens in `Sandbox::display()` after the water pass, depth test off, using the
  same `projection` matrix as the surface renderer (the calibrated projector
  transform on the projector window), modelview = `ds.modelviewNavigational ×
  boxTransform⁻¹`. That puts physically-correct-size text on the sand and also
  shows it in desktop/synth windows.
- **Palette cycle**: 6 high-contrast fg/bg pairs — white/black, black/yellow,
  yellow/navy, black/white, cyan/black, magenta/black — advanced every 0.6 s in
  `frame()` (≈2 full cycles over 7 s). While active, `frame()` calls
  `Vrui::scheduleUpdate()` so animation continues even with a still scene.
- **Failure mode**: if the font fails to load, warn on stderr and keep the label
  pointer null; the command becomes a no-op instead of crashing.

## Alternatives considered

- *Screen-space overlay (clip-space quad like the white calibration rectangle)*:
  simpler matrices, but text size would be projector-resolution-dependent, not
  "1 inch on the sand", and placement would ignore the calibrated box. Rejected.
- *Label rendering inside the world scripts (e.g. OSD via a separate X window)*:
  no GL integration with the projector calibration; rejected.
- *Baking the name into the colormap texture*: absurd; rejected.

## Testing

Hardware-free: `tools/run-synth.sh` (default `SYNTH_SCENE=islands`; use
`SYNTH_SCENE=ramp` only when the old slope scene is specifically needed), send
`worldLabel Coral Lagoon` down `bin/pipe.fifo`, screenshot the window over ~7 s to
verify placement (top-right), palette cycling, and expiry. Then run
`bin/next-world.sh` to verify the scripts fire the label end-to-end, and
`bin/curate-worlds.sh list/active` to verify catalog + rotation integrity.
