# Abyss Sprites — Bitmap Flipbook Creature Upgrade

**Date:** 2026-07-12
**Status:** Approved design, ready for atlas-tool and runtime implementation
**Build:** `~/src/arsandbox-5.1`, branch `feat/fistbump-energy-wave`

## Goal

Replace the procedural SDF creature silhouettes in the abyss game with bitmap
flipbook sprites composited by `share/Shaders/SurfaceAddAbyss.fs`, while keeping
the existing `AbyssGame` behavior state machine unchanged. The upgrade changes
only creature visual representation: the whale and up to six squid/kraken
creatures (`maxCreatures=7` in `AbyssGame.h`) continue to move, target, fight,
respawn, and emit effects through the current CPU game logic.

The SDF path stays available for one release behind a runtime toggle so the live
rig can roll back immediately if atlas loading, shader sampling, or projector
legibility fails.

## Non-goals

- Do not retune the `AbyssGame` state machine or navigation behavior.
- Do not add ambient fish, rays, crabs, gull shadows, or keyed shark/orange-fish
  sprites in phase 1.
- Do not introduce mipmapped atlas sampling or shader-side flipbook state.
- Do not replace the whale model pipeline with the later production model yet.

## Background — what already exists (evolve, don't rebuild)

`AbyssGame.{h,cpp}` already owns the creature array, state machine, position,
heading, scale, species, and dissolve-worthy respawn states. `SurfaceAddAbyss.fs`
already receives per-creature uniforms and paints creatures in deterministic
painter's order. This feature keeps that split:

- CPU: choose the sprite clip, current/next frame UV rects, crossfade amount,
  and dissolve value every frame.
- GPU: transform world position into oriented sprite-local UVs, sample the
  atlas, tint by water depth, dissolve, and premultiplied-over composite in the
  existing order.

The implementation follows `docs/research/research-sprite-rendering-2026-07-09.md`:
flipbook math stays on the CPU, the shader receives already-resolved UV rects,
and sampling avoids mipmaps because the projector scale is fixed and legacy GLSL
1.20 derivatives are unsafe inside varying control flow.

## Locked requirements (user)

1. Replace SDF whale + squid/kraken visuals with bitmap flipbook sprites.
2. Keep `AbyssGame` behavior unchanged; only visual representation changes.
3. Support one whale plus up to six squid/kraken creatures (`maxCreatures=7`).
4. Use a single POT RGBA atlas: `etc/abyss-sprites/atlas.png`.
5. Ship atlas metadata beside it: `etc/abyss-sprites/atlas.json`.
6. Generate sprite definitions at repo root: `AbyssSpriteDefs.h/.cpp`.
7. Retain the SDF path for one release behind `abyssUseSprites`.
8. Add control-pipe command `abyssSprites on|off`.
9. On missing/corrupt atlas, log and automatically fall back to SDF rendering.
10. Require live-rig visual sign-off by the user before merge.

## Assets

### Kraken + squid source strips

Source files:

- `assets/sprites-src/Giant Squid Boss/spr_Giant_Squid_idle_strip17.png`
- `assets/sprites-src/Giant Squid Boss/spr_Giant_Squid_attack_strip17.png`
- `assets/sprites-src/Giant Squid Boss/spr_Giant_Squid_death_strip17.png`

Each strip contains 17 frames. Frame size is 128x128; strip size is 2176x128.

License: MutterPixel Studio. Commercial use and modification are allowed. Resale,
NFT use, and AI-training use are not allowed. The authoritative license text is
the `README.txt` beside the source strips, and the implementation must reference
`assets/sprites-src/SOURCES.md` once the atlas-tool task creates it.

### Whale source model and render pipeline

Source model:

- `assets/sprites-src/whale.glb`

The whale source is Quaternius CC0. The production frames are rendered with
`tools/sprites/render_creatures.py` using Blender 4.3 headless, top-down
orthographic camera, and moody cool-key / teal-rim lighting. Output:

- `assets/sprites-src/whale_frames/`

The first phase uses an 8-frame 512x512 swim clip. Production may later swap in
a realistic Sketchfab model, but it must use the same render pipeline and emit
the same clip contract.

### Deferred phase 2 assets

These assets are explicitly deferred and must not be wired into the phase 1
atlas contract:

- Ambient fish, rays, and crabs from `assets/sprites-src/Ocean Creatures 1-4.png`
  (top-down, 3-frame cycles).
- Gull shadows. No model exists yet.
- `assets/sprites-src/SharkandOrangeFishSprites.png`; this source is RGB with no
  alpha channel and needs keying before use.

## Atlas contract

`tools/sprites/make_atlas.py` produces:

- `etc/abyss-sprites/atlas.png`
- `etc/abyss-sprites/atlas.json`
- `AbyssSpriteDefs.h`
- `AbyssSpriteDefs.cpp`

Atlas requirements:

- Size: single 2048x2048 POT RGBA PNG.
- Packing: 2px gutters around frames.
- Bleed handling: edge extrusion plus RGB dilation under transparent texels.
- Sampling: `GL_LINEAR`.
- Wrap: `GL_CLAMP_TO_EDGE`.
- Mipmaps: disabled.

No mipmaps are used because the sandbox projects at a fixed scale and the
gutters/extrusion solve local linear-filter bleed. Avoiding mipmaps also avoids
implicit-derivative undefinedness in GLSL 1.20 when atlas sampling is guarded by
per-creature branches.

## Architecture

```text
source strips / whale frames
          |
          v
tools/sprites/make_atlas.py
          |
          +--> etc/abyss-sprites/atlas.png
          +--> etc/abyss-sprites/atlas.json
          +--> AbyssSpriteDefs.h/.cpp
                          |
                          v
                 AbyssSpriteAtlas
       Images::readGenericImageFile -> BaseImage::glTexImage2D
                          |
                          v
                AbyssGame creature state
        species/state/phase/pos/heading/scale/dissolve
                          |
                          v
                  CPU flipbook resolver
       rectA[7], rectB[7], blend[7], dissolve[7]
                          |
                          v
              share/Shaders/SurfaceAddAbyss.fs
    world->sprite UV, atlas sample, tint, dissolve, premult over
```

## Runtime design

### CPU atlas loading

Add `AbyssSpriteAtlas`, responsible for loading `etc/abyss-sprites/atlas.png`
and the generated sprite metadata. The atlas image path uses the existing Vrui
image stack:

```text
Images::readGenericImageFile -> BaseImage::glTexImage2D
```

Vrui-14.1 PNG support is verified compiled in for this tree. If either the PNG
or metadata is missing, corrupt, or incompatible with the generated definitions,
the loader logs the failure and disables sprite rendering for the session.

### State-to-clip mapping

CPU code maps existing game states to sprite clips without changing behavior:

- `WHALE_*` -> `WHALE_SWIM`
- `KRAKEN_LURK` -> `KRAKEN_IDLE`
- `KRAKEN_REVEALED` -> `KRAKEN_IDLE`
- `KRAKEN_FIGHT` -> `KRAKEN_ATTACK`
- `KRAKEN_RESPAWN` -> `KRAKEN_DEATH`
- `WHALE_RESPAWN` -> `WHALE_SWIM` plus dissolve-out ramp

The kraken death strip is used only for kraken respawn/death visuals. The whale
has no death strip in phase 1, so whale respawn is represented as swim-frame
dissolve-out.

### Flipbook resolution

Each frame, CPU code computes for each live creature:

- Current frame UV rect.
- Next frame UV rect.
- Crossfade amount.
- Dissolve amount.

The shader receives:

```glsl
uniform vec4 abyssSprRectA[7];
uniform vec4 abyssSprRectB[7];
uniform float abyssSprBlend[7];
uniform float abyssSprDissolve[7];
uniform sampler2D abyssAtlas;
uniform int abyssUseSprites;
```

`abyssSprRectA/B` are current/next frame UV rectangles. `abyssSprBlend` is the
linear crossfade factor. `abyssSprDissolve` is an alpha-threshold dissolve ramp.
`abyssUseSprites` selects sprite rendering; when false, the existing SDF path is
used.

Unit-tested logic covers clip mapping, frame-rect lookup, wrap behavior, and
crossfade behavior. The shader never chooses animation frames.

### Shader compositing

`SurfaceAddAbyss.fs` keeps the existing creature loop and painter's order. For
each creature when `abyssUseSprites != 0`:

1. Transform world position into oriented sprite-local UV using the existing
   per-creature position, heading, and scale uniforms.
2. Map sprite-local UV into `abyssSprRectA[i]` and `abyssSprRectB[i]`.
3. Sample both frames from `abyssAtlas`.
4. Mix samples by `abyssSprBlend[i]`.
5. Premultiply at sample time.
6. Multiply water-depth tint into premultiplied RGB.
7. Apply dissolve as an alpha threshold using `abyssSprDissolve[i]`.
8. Composite premultiplied-over into the accumulated surface color.

This keeps sprite edges stable under linear filtering and prevents non-premult
fringes from leaking through the water tint.

### Rollback and control pipe

The SDF implementation remains compiled and callable for one release. Add:

```text
abyssSprites on
abyssSprites off
```

The command only toggles visual representation. It must not reset the game,
respawn creatures, rebuild navigation, or change creature state.

## Testing and validation

### Unit tests

Add pure-logic tests under `tests/` for:

- State-to-clip mapping.
- Atlas frame-rect math.
- Flipbook wrap timing.
- Current/next-frame crossfade values.
- Missing/corrupt atlas failure mode selecting SDF fallback.

### Synthetic Kinect validation

Run the synthetic validation path with:

```text
tools/run-synth.sh
```

Confirm the shader compiles, atlas loading succeeds, creature count still tops
out at seven, sprite orientation follows heading, dissolve ramps are visible,
and `abyssSprites on|off` switches between sprites and SDFs without changing
game state.

### Live-rig sign-off

Before merge, the user must visually approve the sprite upgrade on the live rig.
The sign-off should check projector scale, water tint, sprite edge quality,
kraken readability, whale readability, dissolve legibility, and immediate SDF
rollback through the control pipe.

## Phase 2 roadmap

- Fish schools from `Ocean Creatures 1-4.png`, using top-down 3-frame cycles.
- Gull shadows via EGG-15 once a gull-shadow source/model exists.
- Realistic whale model swap through the same Blender render pipeline and clip
  contract.
- Keyed `SharkandOrangeFishSprites.png` once alpha extraction/keying is solved.

## Risks / constraints

- Pixel-art upscale softness: 128x128 squid frames may project around 300px.
  If they read soft on sand, mitigate by 2x nearest-neighbor pre-scale in the
  atlas before linear sampling.
- License constraints: MutterPixel Studio assets allow commercial use and
  modification, but prohibit resale, NFT use, and AI-training use. Preserve
  `README.txt` and the generated `assets/sprites-src/SOURCES.md` reference.
- Atlas failure: missing/corrupt PNG or JSON must log and auto-select SDF
  fallback, not crash the live rig.
- Legacy GLSL 1.20: avoid shader-side frame selection, implicit mipmap
  derivatives, and dynamic behavior that depends on unavailable modern shader
  features.
- Live visual quality: synthetic validation proves loading and logic, but final
  legibility depends on projector focus, sand color, water tint, and venue light.
