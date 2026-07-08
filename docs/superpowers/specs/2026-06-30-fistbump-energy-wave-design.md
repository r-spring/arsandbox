# Fistbump Energy Wave — Design

**Date:** 2026-06-30
**Component:** SARndbox-fork (Augmented Reality Sandbox 2.8)
**Status:** Approved (Approach A), implemented on branch `feat/fistbump-energy-wave`

## Summary

When two users fist-bump their hands over the sandbox, a glowing energy ring
expands outward from the point of impact: the projected topographic colors are
warped at the wavefront and tinted with a configurable glow, and a pulse is
injected into the existing water simulation so any water present also splashes
and radiates. The effect is the classic "stone in a pond," dressed up as a
sci-fi shockwave.

## Decisions (locked)

- **Ripple medium:** *Hybrid* — a shader color shockwave (glowing ring + warp)
  on the terrain colors **and** a water pulse into `WaterTable2`.
- **Trigger rule:** *Fists + approach* — both blobs must look fist-like, be
  closing on each other above a speed threshold, then make contact (or merge).
- **Wave look:** *Glowing ring + warp* — expanding bright ring (configurable
  color) that also displaces the topo colors at its wavefront.
- **Rendering approach:** *A — in-shader shockwave* in `SurfaceRenderer`'s
  single-pass fragment shader (not a full-screen post-process pass).

## Architecture

Two layers. A **pure-logic detection pipeline** (zero Vrui/OpenGL deps, fully
unit-testable with a vanilla compiler) and a **thin rendering integration**
(needs the Vrui/Kinect build to run). Data flows one direction:

```
HandExtractor::HandList  (existing, per frame)
        │  (Sandbox adapter -> HandSample, incl. new fingerCount)
        ▼
HandTracker      -> persistent ids + smoothed velocity + fist confidence
        ▼
FistBumpDetector -> BumpEvent at impact midpoint (cooldown-debounced)
        ▼
ShockwaveManager -> pool of active Shockwaves (single source of truth)
        ├──> SurfaceRenderer fragment shader  (glow + warp on terrain colors)
        └──> WaterTable2 addRenderFunction     (water pulse at the ring)
```

### Pure-logic components (new, namespace `FistBump`)

- **`FistBumpTypes.h`** — `Vec2`, `HandSample`, `TrackedHand`, `BumpEvent`.
  Depth-image pixel space throughout. No external dependencies.
- **`HandTracker`** — greedy nearest-neighbor association of this frame's
  `HandSample`s to existing tracks (within `maxMatchDist`); EMA-smoothed
  velocity; EMA-smoothed fist confidence from `fingerCount <= fistMaxFingers`;
  retains unmatched tracks as recently-lost for `lostLinger` seconds so the
  detector can see a merge.
- **`FistBumpDetector`** — for each pair of currently-tracked fist-confident
  hands, fire when closing speed (component of relative velocity along the line
  joining them) exceeds `minClosingSpeed` and center distance falls within
  `contactDistFactor*(r1+r2)`. Also fires on the *merge* case: two hands that
  were closing as fists both vanish within `mergeWindow`. Impact point is the
  midpoint; strength = clamp(closingSpeed / maxStrengthSpeed, 0..1).
  Spatial+temporal cooldown (`cooldown`, `cooldownRadius`) debounces repeats.
- **`Shockwave` / `ShockwaveManager`** — a `Shockwave` advances as
  `radius = speed*age` (clamped at `maxRadius`) with amplitude decaying over
  `lifetime`. The manager spawns from a `BumpEvent` (strength scales amplitude),
  retires expired waves, and caps simultaneous waves at `maxActive` (== shader
  uniform array size; oldest is replaced when full).

### Rendering integration (edits to existing files)

- **`HandExtractor.{h,cpp}`** — add `int fingerCount` to the `Hand` struct and
  populate it from the existing corner detector (count corners with
  `cornerType==+1`, i.e. finger tips). This is the only new signal the
  detection pipeline needs that isn't already exposed.
- **`SurfaceRenderer.cpp`** (single-pass surface fragment shader) — add a
  `shockwave` uniform array (origin, radius, ringWidth, amplitude, color) plus a
  uniform count. Per fragment: for each active wave compute distance to origin;
  near the wavefront (`|d - radius| < ringWidth`), offset the elevation/color
  texture-coordinate lookup radially (the *warp*) and add `color * falloff`
  (the *glow*). Gated by a uniform count of 0 so the default render path is
  unchanged when no waves are active. New C++ setter uploads the array each
  frame from `ShockwaveManager::active()`.
- **`Sandbox.{h,cpp}`** — own the three pipeline objects; in `frame()`, after
  locking the new hand list, build `HandSample`s (using `fingerCount`), run
  tracker → detector → manager; map active-wave origins into the surface
  shader's coordinate space and into the water table's space; push waves to each
  per-window `SurfaceRenderer`; register/unregister a water-pulse
  `AddWaterFunction` exactly as the existing `addWaterFunction` is managed; parse
  config.
- **`makefile`** — compile the three new objects (`HandTracker`,
  `FistBumpDetector`, `Shockwave`; `FistBumpTypes.h` is header-only).
- **`etc/SARndbox-2.8/SARndbox.cfg`** — expose all tunables (below).

## Coordinate spaces

**Correction from recon:** `HandExtractor::Hand::center` is in **camera space**,
not depth-image pixels (the header comment is wrong; `depthProjection.transform()`
is applied before storing). World units are **centimeters** in a standard SARndbox
calibration (confirmed from `BoxLayout.txt` and the cm-based help text).

Detection therefore runs in the **base-plane planar frame** (world units): the
Sandbox adapter maps each camera-space hand center through
`waterTable->getBaseTransform()` and takes its `(x,y)`. The pure logic needs no
further projections. A `BumpEvent.position` (base-plane `x,y`) is then:
- reconstructed to a **camera-space 3D point** via `baseTransform.inverseTransform`
  for the water pulse (reusing `addWater()`'s disk-rendering machinery), and
- fed to the **surface shader** which computes ring distance against a
  camera-space `varying vec3 shockwaveCc` (the normalized `vertexCc`), so the
  same 3D origin serves both render halves with no window/projection dependency.

## Configuration (SARndbox.cfg, with defaults)

Distances/speeds are in **world units (cm)**. These are calibration-dependent
starting points and should be tuned on hardware.

| Key | Default | Meaning |
|---|---|---|
| `fistBumpEnabled` | true | Master enable for the feature |
| `fistMaxFingers` | 1 | `fingerCount <=` this counts as a fist |
| `fistHandMatchDist` | 8.0 cm | Max frame-to-frame hand association distance |
| `fistMinConfidence` | 0.5 | Required smoothed fist confidence per hand |
| `fistMinClosingSpeed` | 40 cm/s | Min closing speed to count as a bump |
| `fistContactDistFactor` | 1.5 | Contact when dist <= factor*(r1+r2) |
| `fistCooldown` | 1.0 s | Suppress repeats near a recent bump |
| `fistCooldownRadius` | 10 cm | Spatial radius for cooldown |
| `fistMaxStrengthSpeed` | 120 cm/s | Closing speed mapped to full strength |
| `waveSpeed` | 30 cm/s | Ring expansion speed |
| `waveMaxRadius` | 50 cm | Ring stops growing |
| `waveRingWidth` | 3 cm | Wavefront half-thickness |
| `waveLifetime` | 2.0 s | Time to full fade |
| `waveBaseAmplitude` | 1.0 | Amplitude for a full-strength bump |
| `waveColor` | (0.3,0.6,1.0) | Glow color (electric cyan) |
| `waveMaxActive` | 8 | Simultaneous waves (== shader array size) |
| `waveWaterStrength` | 1.0 | Water-pulse intensity at the ring |

All values are read with `cfg.retrieveValue<...>("./key", default)`, matching
SARndbox's existing config style, so the feature works with no config edits.

## Adversarial review & repairs

Three parallel reviewers audited the shader, Sandbox wiring, and pure logic.
The shader passed (uniform query/upload walks verified in lockstep; `[24]` array
sized for the worst-case 21 uniforms; zero-wave path bit-identical). Repairs made:
- **M1 (HandTracker):** velocity used a global `dt`; a track reacquired after a
  dropout got wildly inflated velocity (→ spurious bumps). Now uses each track's
  own `lastSeenTime`. Regression test added.
- **M2 (FistBumpDetector):** intra-frame cooldown dropped legitimate simultaneous
  distinct bumps and burst on 3 hands. Rewritten to gather candidates, de-dup by
  **shared hand id**, and record fires only after acceptance. Two regression tests.
- **N2 (Shockwave):** the ring was culled the instant it hit `maxRadius`. Now
  `maxRadius` only caps expansion; expiry is lifetime-only. Test updated.
- **Units:** comments/defaults corrected from "pixels" to cm; `minClosingSpeed`
  and `maxStrengthSpeed` retuned for a deliberate bump.
- **Shader hardening:** guard `ringWidth<=0`; zero-init the uniform arrays.

## Error handling & edge cases

- No hands / one hand → pipeline produces no events; render path is a no-op.
- Same person clasping their own two hands can satisfy "two fists meet"; the
  *approach-speed* gate plus cooldown keep this from firing constantly, and the
  strict trigger was an explicit choice.
- Blob merge at contact (two fists become one depth blob) is handled via the
  recently-lost track window, not treated as a miss.
- Uniform array overflow is impossible: `maxActive == shader array size`, oldest
  replaced when full.
- Feature fully disabled via `fistBumpEnabled=false`; shader stays on the
  zero-wave fast path.

## Testing strategy

- **Pure logic (runs here):** assert-based unit tests for `HandTracker`,
  `FistBumpDetector`, and `ShockwaveManager`, compiled with
  `-std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined`. Scenarios:
  id stability across frames, velocity estimation, fist-confidence smoothing,
  a genuine approaching-fists bump (fires once), a slow non-bump (no fire),
  cooldown suppression, the merge case, shockwave radius/amplitude evolution and
  retirement, and the `maxActive` cap. Run via `SARndbox-fork/tests/run_tests.sh`.
- **Integration (cannot run in this environment):** the installed Vrui is 14.1
  but SARndbox 2.8's makefile targets Vrui 8.0, and there is no Kinect/projector
  here — a full build is out of scope for automated verification. The
  integration edits are verified by adversarial code review and by following the
  existing `addWater`/`SurfaceRenderer` patterns exactly. This limitation is
  reported honestly rather than papered over.

## Out of scope

Sound effects, triggering world-switches on a bump, networked/multi-sandbox
sync, and any change to the existing rain/water tools. This feature only adds
the fistbump-triggered energy wave.
