# Into the Deep — AR Sandbox festival feature (design spec)

**Date:** 2026-07-02
**Target tree:** `~/src/arsandbox-5.1` (branch `feat/fistbump-energy-wave`; the build that RUNS on the Kinect v2)
**Context:** A nautical "Into the Deep" installation for a music festival. The sandbox already ships the fistbump energy-wave, a world switcher + custom colormaps, color-cycle animation, configurable water color, and a control pipe. This spec adds a cohesive deep-ocean experience on top of that base.

---

## 1. Vision

A pitch-black abyss where **bioluminescence is the only light**, and everything responds to how the crowd shapes and stirs the seabed. Three interlocking systems, shipped in phases so each phase is independently valuable and runnable:

1. **Nautical preset pack** — a curated set of ocean-depth "worlds" (colormap + water + cycle settings), ordered as a **descent** from sunlit shallows to the hadal trench, driven by the arcade buttons. Pure config; no compile. *Ships first.*
2. **Bioluminescence + sparkling crustaceans (`BioField`)** — a GPU field, cloned from the upstream `GrowthTable`, composited onto the surface. Stillness grows steady sparkle beds in an elevation band; disturbance flares a glowing wake and reveals hidden creatures.
3. **Sperm whale vs. kraken game (`AbyssGame` + `NavField`)** — creatures rendered as glowing silhouettes on the dark water. Whales start in the shallows; krakens lurk in deep basins. The crowd digs channels (terrain below a virtual sea level) so a whale can descend to a kraken; when they meet they **fight**, with the outcome tilted by how the terrain was sculpted.

**Locked design decisions (from brainstorming):**
- **Direction:** started as a "fast nautical reskin," expanded into an interactive game. Preset pack still ships first as the guaranteed win.
- **Trigger:** the arcade buttons (DragonRise USB gamepad at `/dev/input/js0`) drive world switching and game actions.
- **Navigation model:** a **fixed virtual sea level**. `navigable(cell) = terrainElevation < seaLevel − whaleDraft`. Deterministic, instant, independent of the fluid sim. Dig sand below the line to open channels.
- **Fight:** **player-influenced.** Whale strength = f(channel bottleneck width + descent quality); kraken strength = f(lair depth/enclosure). Compare (+ small drama-RNG) → winner; loser respawns. No hard timer — festival drop-in friendly.
- **Bioluminescence as interaction:** the "certain circumstances" are **disturbance + darkness** — stirring the water/sand flares a blue-green glow in the wake (the real dinoflagellate *sea-sparkle* phenomenon), visible only in the dark deep zones, and it **reveals the otherwise-invisible kraken**.
- **Creatures:** **sperm whale vs. giant squid (kraken)** — the iconic abyssal battle (blue whales eat krill; sperm whales fight squid).

---

## 2. Architecture — how it attaches to the existing code

All integration seams verified against the current 5.1 source. Everything clones a pattern the tree already uses.

### 2.1 GPU field: `BioField` (clone of `GrowthTable`)
A `GLObject` holding a `BufferedTexture<2>`-style RGBA32F ping-pong grid at the **water grid size** (`waterTableSize`, default 640×480), updated by a fragment shader each frame. Cloned almost verbatim from the upstream `GrowthTable` (see `docs/superpowers/specs/growthtable-reference.md` companion or the extraction in the plan).

**State packing (one texel per cell):**
- `R` = crustacean bloom density (0..1), gated to an elevation band, grown by stability.
- `G` = per-cell stability timer (seconds of no disturbance, normalized).
- `B` = bioluminescent wake glow (decaying), driven by disturbance.
- `A` = reserved (e.g. creature-proximity glow / kraken reveal mask).

**Inputs each step (read-only, exactly like GrowthTable):**
- `bindBathymetryTexture()` — terrain elevation (vertex-centered, size−1).
- `bindQuantityTexture()` — water surface `w`; depth = `w − bathymetry`.
- A **disturbance value** — computed by keeping a previous-bathymetry copy inside `BioField` and diffing current vs. previous each frame (one extra R32F texture + a subtract). This single disturbance field drives both the crustacean stability reset and the wake glow. (FrameFilter's stable/instable flag is a secondary signal but the bathymetry diff is in the right coordinate space and is what we use.)

**Update site:** `Sandbox::display()`, immediately after the water substep loop and the `GridRequest` handling, before `dataItem->waterTableTime` is stamped (mirrors where GrowthTable's `runSteps` is called). GL context is live and this frame's bathymetry/quantity are current.

**Composite:** a new `share/Shaders/SurfaceAddAbyss.fs` declaring `void addAbyss(in vec2, inout vec4);`, wired into `SurfaceRenderer::updateSinglePassSurfaceShader` alongside `SurfaceAddWaterColor.fs`, sampling the BioField at the existing `waterTexCoord` varying (same sim-grid space). Registered inside the `if(waterTable!=0 && dem==0)` uniform block; **`setNumUniforms` must be raised** from its current value (the growth port bumped 16→17; recount for our uniforms — budget for `biofieldSampler` + a small params vec + creature uniforms). Toggling the overlay bumps `surfaceSettingsVersion` to force a shader rebuild. Add `SurfaceAddAbyss.fs` to the `IO::FileMonitor` watch list for live editing.

### 2.2 CPU game logic: `AbyssGame` + `NavField`
Pure-logic modules (no Vrui/GL dependency where possible), cloning the **fistbump** pattern (`Shockwave`/`ShockwaveManager` value module + a thin render/uniform hook):
- **`NavField`** — coarse CPU grid (~128×96) holding the navigable mask + a flood/distance field from each kraken across navigable cells. Recomputed only when terrain changes (debounced off the disturbance signal). Whale follows the negative gradient; unreachable → idles at the nearest barrier gap.
- **`AbyssGame`** — owns creatures (whales, krakens), round/respawn state, and the fight resolution. Value types like `Shockwave`; a manager like `ShockwaveManager`.

**Terrain access:** the CPU logic reads terrain via the existing bathymetry readback path (`WaterTable2::readBathymetryTexture` / the `GridRequest` machinery already used by the remote server), giving elevation in water-grid coordinates — the same space as the surface shader. This avoids per-pixel depth unprojection.

**Update site:** `Sandbox::frame()`, in the same block where shockwaves are gathered and pushed to renderers (~L1601–1631). `AbyssGame::update(now, terrain)` runs, then creature state is pushed to each `SurfaceRenderer` via a new `setCreatures(...)` (exactly like `setShockwaves(...)`).

**Creature rendering:** creatures are drawn inside `SurfaceAddAbyss.fs` as oriented SDF silhouettes (capsule + fluke for whales; mantle + tentacles for krakens), passed as `uniform vec4 creatures[N]` (position, heading, phase, species/scale) — following the shockwave-array uniform precedent (fixed-size array + `if(i>=count)break;` loop, legacy GLSL 1.20). Glow-outlined, depth-gated to dark deep water so they only read against near-black surface.

### 2.3 Control + config
- **Control-pipe commands** (added to the dispatch chain in `Sandbox::frame()` before the final `else`): `abyss <on|off>`, `abyssReset`, `seaLevel <cm>`, `whaleDraft <cm>`, `spawnWhale`, `spawnKraken`, `crustBand <centerCm> <widthCm>`, `bioGain <x>`, `crustBloomTime <s>`, plus reuse of existing `waveBurst` (sonar ping) and `addWater` (tide). Follows the `waveBurst`/`addWater` implementations exactly (simple member writes / manager calls on the foreground thread).
- **Config keys** in `etc/SARndbox.cfg` under `section SARndbox`, read in the constructor with `cfg.retrieveValue<T>("./key",default)` (cm distances multiplied by `sf`): `abyssEnabled`, `seaLevel`, `whaleDraft`, `numWhales`, `numKrakens`, `crustBandCenter`, `crustBandWidth`, `crustBloomTime`, `bioWakeGain`, `bioWakeDecay`, etc.
- **Makefile:** add `BioField.cpp`, `NavField.cpp`, `AbyssGame.cpp` to `SARNDBOX_SOURCES`.

### 2.4 Only the single-pass surface path is live
The shadowed/global-ambient two-pass path is `#if 0`'d. All edits target `updateSinglePassSurfaceShader` + `renderSinglePass` only.

---

## 3. Phase 1 — Nautical preset pack + arcade daemon (ships first, no compile)

### 3.1 Six ocean-depth worlds (a descent)
Each = a `.cpt` colormap in `etc/` + a world script in `bin/` sending control-pipe commands (colorMap, waterColor, waterReflectionColor, useContourLines, contourLineSpacing, colorCycle, waterSpeed, rainStrength). `.cpt` format: `<height_cm> <R> <G> <B>` per line, 0–255, range ≈ −40..+25, shore at 0.0.

1. **Coral Lagoon** (sunlit shallows) — teal→turquoise→sand→coral; bright turquoise water; contours on as "depth soundings"; cycle off; lively water.
2. **Kelp Forest** (the drop-off) — deep green→olive→amber→dappled; mossy green-teal water; soft contours; slow cycle.
3. **Twilight Zone** (mesopelagic) — indigo-black→deep blue→blue→light-shaft cyan; deep blue water; contours off; slow drift cycle; slow water.
4. **Bioluminescence** (midnight zone, the showpiece) — near-black→abyss→living cyan→magenta bloom; near-black water with cyan glow reflection; **color-cycle on, medium** (glow shimmers); contours off. Default idle world.
5. **Hydrothermal Vents** (black smokers) — basalt→rock→ember→white-hot; dark warm-tinted water; subtle cycle; contours off.
6. **The Abyss** (hadal trench) — blue-black→pressure-violet→ghost; blackest water, no reflection; very slow ghostly cycle; one faint sounding line.

Ordered in `etc/worlds.list` as the descent (1→6). Optionally keep `ArcticCrystal` as a "polar sea" bookend.

### 3.2 Arcade-button daemon
A Python daemon (`bin/arcade-buttons.py`) reading `/dev/input/js0` (DragonRise gamepad; 8-byte joydev structs, no sudo). Button map (7 buttons, nautical framing):
- **Next world** (descend) → `bin/next-world.sh`
- **Previous world** (ascend) → `bin/previous-world.sh`
- **Add water** (rising tide) → `addWater +step`
- **Reduce water** (low tide) → `addWater -step`
- **Cycle faster** (bioluminescence shimmer up) → tracked speed state, `colorCycle 1 <speed>` to a cap
- **Cycle slower** → speed down; below a floor → `colorCycle 0`
- **Sonar ping** → `waveBurst 1.0`

The daemon: tracks color-cycle speed state; writes to `bin/pipe.fifo`; handles js0 disconnect/reconnect gracefully (Kinect/gamepad may be unplugged); config-file button-number → action mapping. Ships with a **capture helper** (`bin/capture-buttons.py`) that prints the js0 button number as each physical button is pressed (the mapping is unknown until captured on the real hardware; `/dev/input/js0` is currently absent).

### 3.3 Phase 1 testing
`tools/run-synth.sh` launches SARndbox with the synthetic stream (no Kinect). Each world script and `addWater`/`waveBurst`/`colorCycle` are exercised through `bin/pipe.fifo` (see `tools/README-synth.md`). The daemon logic is unit-testable against a mock event source; live js0 needs the hardware.

---

## 4. Phase 2 — BioField (bioluminescent wake + sparkling crustaceans)

Port `GrowthTable` → `BioField` (extraction provided in the implementation plan). Replace the two-species Gray-Scott update with:
- **Crustacean bloom (`R`, gated by `G`):** where elevation ∈ `[crustBandCenter ± crustBandWidth/2]`, the stability timer `G` climbs while disturbance is ~0 and resets on disturbance; bloom `R` rises toward 1 as `G` crosses a threshold (bloom in ~`crustBloomTime` s) and decays when disturbed. Rendered as drifting bioluminescent sparkle points, densest at band center.
- **Wake glow (`B`):** `B += bioWakeGain * disturbance`, decays by `bioWakeDecay` each frame; rendered as a blue-green bloom in the dark. Reveals nearby krakens (feeds `A`).
- **Composite** via `SurfaceAddAbyss.fs`, gated to dark/deep water (low elevation, near-black base), added as emissive glow over the water tint. IQ cosine palette for the sparkle/glow hues (cyan-teal survives ambient light best).

Testing: shaders compile at runtime in a real GL context under the synth stream. To exercise disturbance/stability, extend `tools/synth-kinect.cpp` to emit a **time-varying scene** (a hill that shifts, or a moving trench) so the bathymetry-diff disturbance term is non-zero — the README already flags "synthesize a stream with moving blobs later" as the intended next step.

---

## 5. Phase 3 — Sperm whale vs. kraken game

- **`NavField`**: sea-level plane navigable mask + multi-source flood from krakens; whale gradient-follow; "dig here" idle behavior at barriers; a discovered channel renders as a flowing bioluminescent current (the distance field).
- **`AbyssGame`**: spawn whales in shallows, krakens in deep basins; state machine WANDER→DESCEND→ENGAGE→FIGHT→(respawn loser); player-influenced outcome from channel/lair geometry; sonar-ping (`waveBurst`) on strike.
- **Creature SDF rendering** in `SurfaceAddAbyss.fs`; uniforms pushed like shockwaves.
- **Arcade tie-in**: buttons for `spawnWhale` / `spawnKraken` can join the map.

Testing: extend the synth stream to script a "dig a channel" terrain animation to validate pathfinding connectivity and the fight trigger end-to-end without hardware; final legibility, palette, and fight tuning need the projector on real sand (the v2).

---

## 6. Risks / constraints

- **Runtime visual validation** without the projector is limited; the synth stream validates compilation, logic, and connectivity, not final look/tuning. Creature legibility on rippled sand is the main art risk — mitigated by keeping creatures in dark deep zones (high contrast) and depth-gating.
- **`setNumUniforms` overflow** in the surface shader is a hard build-time throw — must recount and raise when adding BioField/creature uniforms.
- **GLSL is legacy 1.20** (no `#version`, `gl_FragColor`, `texture2DRect`, rectangle textures, never assign to a `uniform` — the Mesa `snowMelt` bug precedent).
- **js0 not present now**; the DragonRise mapping must be captured on hardware. Daemon must fail gracefully when absent.
- **Path constraint:** the build tree must stay space-free (`~/src/arsandbox-5.1`), not the monorepo path.
- **Scope:** Phase 1 is ship-ready and low-risk; Phases 2–3 are a genuine multi-session C++/GLSL build. Deliver Phase 1 first.

---

## 7. Build/run reference

- Build: `cd ~/src/arsandbox-5.1 && make config && make -j12 VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make`
- Run (no hardware): `tools/run-synth.sh` (regenerate: `tools/run-synth.sh regen 120`)
- Run (live v2): env `LD_LIBRARY_PATH=/usr/local/lib DISPLAY=:0 …` then `./bin/SARndbox -uhm -cp bin/pipe.fifo` (add `-fpv` after projector calibration).
- Control pipe: `printf 'cmd args\n' > bin/pipe.fifo`.
