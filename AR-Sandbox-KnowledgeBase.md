# AR-Sandbox — Project Knowledge Base

> **Consolidated 2026-07-07:** this KB and all docs now live in the single source-of-truth
> repo **`~/src/arsandbox-5.1`** (the live buildable fork). The former split — where docs
> lived in a separate `~/Dev Stuff/AR-Sandbox` archive because that path's space breaks
> Vrui's make — is retired; that archive is a cold backup only. Passages below that call
> `~/src/arsandbox-5.1` "the external/running build" or this repo "the archive" are
> pre-consolidation framing; mentally substitute "this repo" for the live build.

> Definitive engineering reference for this project. Audience: an engineer doing future work on it. Repo root: `~/src/arsandbox-5.1` (was `~/Dev Stuff/AR-Sandbox` before the 2026-07-07 consolidation). Originally synthesized from 16 subsystem reviews; restructured 2026-07-02 morning when the repo was consolidated (authored work → `ARSandbox-authored/`, vendored trees removed in `b7b66a8`); **rewritten 2026-07-02 evening** to fold in the day's feature wave in the external running build (Into the Deep Phases 1–3, CrustField, Hand Halos, wake/lava shaders, the fidelity pass + OKLCH palette system, CFL amortization, synthetic-Kinect tooling, arcade/keyboard input) and the in-flight Living Reef feature. **Updated 2026-07-05** for the reaction-diffusion wave: the height-coupled Gray-Scott overlay (built in the new `~/src/arsandbox-rd` worktree, then ported into the festival build as a self-running mode), mouse sand sculpting, the no-automatic-water product rule + looping festival demo, the Deep Hunt whale/squid ecosystem, and refreshed tree/push state. The derived `.odt` is auto-regenerated from this file; the `.docx` variant was retired 2026-07-02.

---

## 1. Executive summary

The AR-Sandbox is an Augmented Reality Sandbox: a Microsoft Kinect depth camera scans the surface of a physical sandbox from above, software builds a real-time elevation model, and a calibrated projector paints a topographic colormap, contour lines, hill-shading, and a real-time GPU shallow-water (Saint-Venant) simulation back onto the sand so that virtual topography registers with the real sand to roughly 1 mm. The canonical implementation is Oliver Kreylos's C++ SARndbox application, a Vrui VR-toolkit program that depends on Kreylos's separate Kinect 3D Video Capture library.

**This repo is the archive of our authored work plus documentation; the builds that actually run live outside it** (its path contains a space, which breaks Vrui's make system outright). The live system is `~/src/arsandbox-5.1` — upstream SARndbox 5.1 + Vrui-14.1 + Kinect-5.1, branch `feat/fistbump-energy-wave` — and as of 2026-07-02 evening one binary carries the entire feature set:

- **Fistbump energy-wave** (two users fist-bump → an expanding energy ring warps the projected colors and pulses the water), hardened by a 23-fix adversarial review round, upgraded to a wave-packet crest profile.
- **Eleven curated worlds** — a six-world nautical "Into the Deep" descent (festival theme) plus the five original fantasy presets — with a catalog/playlist curation system and per-world control-pipe scripts.
- **Into the Deep Phase 3 game**: a whale-vs-kraken creature simulation (CPU Dijkstra nav grid + state machines) rendered as SDF silhouettes that only appear over dark deep zones; the crowd digs channels to let the whale reach the kraken, and fights are player-influenced circling duels. Since 2026-07-05 it is evolving in place into **Deep Hunt** (§4n): the kraken reskinned as a squid school (≤5, population scaled by deep-cell area), one blue whale that patrols the shallows and every 2–3 minutes dives to hunt the nearest squid — and always wins.
- **CrustField** "sparkling crustaceans": a GPU ping-pong field that grows bioluminescent crust on undisturbed terrain in an elevation band and dies back where sand is reshaped.
- **Hand Halos** (per-hand glow rings so users see they're tracked), **Bioluminescent Wake + Living Lava** water shading, **luma-preserving color cycling**, and an **OKLCH palette system** that generates all six nautical colormaps on one documented color spine.
- **Height-coupled Gray-Scott reaction-diffusion** (2026-07-04/05, §6a): a `ReactionField` GPU overlay whose feed/kill parameters follow terrain elevation (spots low, labyrinth mid, worms high) — built and tuned in the `~/src/arsandbox-rd` worktree, then ported into this build as a self-running festival mode (auto-seeding, IQ-cosine "living tissue" palette).
- **Mouse sand sculpting** (`SandSculptTool`, keys e/x, §4k): a persistent depth-offset layer applied before the depth renderer, so colormap, contours, water, crust, and creature nav all react as if the sand physically moved.
- The **no-automatic-water product rule** (§4l): `waveWaterStrength 0.0` — fistbump waves, wave bursts, and sonar pings are purely visual rings; water enters only via the rain/dry keys and tools. The festival demo (`tools/desktop-synth-demo.sh`) loops 10-minute cycles indefinitely and drains startup slosh.
- **CFL amortization** in the water sim — a ~6× frame-cost win (median 20.0 ms → 3.2 ms) that eliminates the per-sub-step `glReadPixels` stall.
- A **synthetic Kinect stream** (`tools/run-synth.sh`) so the whole stack runs and is benchmarked with **no hardware**, plus arcade-button and keyboard input surfaces for festival operation.

Everything above is committed on `feat/fistbump-energy-wave` in `~/src/arsandbox-5.1` and validated end-to-end on the synthetic stream. The branch is now **pushed to `fork` through `e257ae6`**; as of 2026-07-05 evening it sits **6 commits ahead** (the RD port + Deep Hunt work) and the tree is under **active parallel development** — Deep Hunt commits landed mid-audit, and a 7th commit (`bb5d788`, RD reseeds on terrain disturbance) landed during verification; treat commit counts as a floor. **Nothing has been seen on the physical projector yet** — calibration and on-sand tuning are the standing next steps (§12).

A further feature, the **Living Reef** (two competing coral species via two-species Gray-Scott reaction-diffusion, gated by terrain and water), is built and validated on the synthetic sensor in a third, isolated clone (`~/src/arsandbox-upstream/arsandbox`), currently paused with two known bugs and an untested fix in flight (§6b).

The most serious open code issues remain a **known memory-safety issue in the network streaming client** (upstream code; details withheld until reported upstream), the hardcoded `/home/dad` paths that break the archived world-cycler, and the abandoned non-compiling 2.8-era Gray-Scott experiment kept for reference — a concept since rebuilt properly as §6a's `ReactionField` (§11).

---

## 2. System map — the five trees

**Worktree structure (discovered 2026-07-05):** `~/src/arsandbox-5.1`, `~/src/arsandbox-rd`, and `~/src/arsandbox-classic` (detached at `9f653b0`, the pre-worlds fistbump state) are **linked git worktrees sharing one object store** (`git worktree list`), with shared remotes: `fork` = `r-spring/arsandbox` (fetch+push), `origin` = `vrui-vr/arsandbox` (fetch-only; push URL neutered per the never-push-to-Kreylos policy).

| Tree | What it is | State (2026-07-05) |
|---|---|---|
| **`~/Dev Stuff/AR-Sandbox`** (this repo, GitHub `r-spring/AR-Sandbox`) | Archive of authored work (`ARSandbox-authored/`) + design docs (`docs/`, incl. the 2026-07-05 `workspace-fix-guide.md` + critique — §10) + this KB. Cannot host a build (space in path). Also holds unrelated deep-research-skill artifacts (`research-*.{md,json}`). | Branch `feat/fistbump-energy-wave`, **pushed (0 ahead of origin)**. Untracked: `.ultra/` run ledgers + the two workspace-fix docs. |
| **`~/src/arsandbox-5.1`** (worktree, branch `feat/fistbump-energy-wave`) | **The running festival build.** Upstream SARndbox 5.1 + all live features. Builds against installed Vrui-14.1/Kinect-5.1; runs on the real Kinect v2 (serial V2-070654640947) and on the synthetic stream. | HEAD `642f862`, **6 ahead of `fork`** (pushed through `e257ae6`); under **active parallel development** (Deep Hunt commits landed mid-audit — treat git state as volatile). Dirty: `tools/run-synth.sh` (read-write FIFO-keepalive fix). Untracked: synth-abyss stream cache incl. a **~876 MB `.depth` file that is NOT gitignored** — `git add -A` hazard. |
| **`~/src/arsandbox-rd`** (worktree, branch `feat/reaction-diffusion`) | **Standalone reaction-diffusion build** (§6a): worlds-era base (`47f5e16`) + the height-coupled Gray-Scott `ReactionField`, fistbump parked. Its `run-synth.sh` still clobbers `etc/BoxLayout.txt` (no `-slf`) and has no `SYNTH_SCENE` switch. | HEAD `be2886d`, clean; 6 RD commits (2026-07-04); **branch is local-only — not on `fork` at all** (unpushed-work risk, §11). |
| **`~/src/arsandbox-upstream/`** (Vrui + Kinect + arsandbox clones of github.com/vrui-vr) | **Living Reef dev clone** — fully isolated from the running build. Vrui 14.1 + Kinect 5.1 dev-installed inside it; stock SARndbox 5.1 + the GrowthTable feature. Validation harnesses (`growthdump.sh` etc.) sit beside it. | Unchanged since 2026-07-02: feature work is **uncommitted working-tree state** (6 modified + 7 new files). Paused; handoff at `~/src/arsandbox-upstream/LIVING_REEF_HANDOFF.md`. |
| **`~/src/arsandbox-main`** | The original 5.0 worlds-only build (scripts still hardcode stale `/home/dad` paths). Its features were merged into arsandbox-5.1. | Redundant, kept. |

**Repo layout here:** `ARSandbox-authored/ARSandbox-with-worlds/` (main authored fork: control-pipe extensions, world presets, texture-warp/color-cycle, RemoteServer/SandboxClient + Huffman codec) and `ARSandbox-authored/fistbump-sarndbox2.8/` (fistbump overlay on SARndbox-2.8 + abandoned Gray-Scott files); `docs/superpowers/specs/` (fistbump design spec); `ARSandbox-authored/README.md` (rebuild kit instructions). The vendored upstream trees were removed 2026-07-02 (`b7b66a8`) — everything is still in git history.

**Provenance trap (standing):** ARSandbox-with-worlds is based on a *newer* upstream (~5.0/Vrui-13.1 era). Diffing it against SARndbox-2.8 massively overstates authored work — much of the delta is Kreylos's own 2.9–5.0 changes (`Shader`/`TextureTracker`/`BufferedTexture`, snow, Engineering water mode, `PropertyGridCreator`, the Huffman grid codec). The `fistbump-sarndbox2.8/` file set, by contrast, *is* the verified exact diff vs pristine 2.8.

---

## 3. How it works: the SARndbox data pipeline

The upstream architecture that all authored work extends (2.8 through 5.1 share this design; 5.1 refines the GPU plumbing with `Shader`/`TextureTracker`/`BufferedTexture`).

**Single Vrui application.** There is no separate `main()`. `Sandbox : public Vrui::Application, public GLObject` is launched by `VRUI_APPLICATION_RUN(Sandbox)`. Vrui owns the main loop and calls: constructor (wiring), `frame()` (per-frame foreground input), `display()` (per-window render, drives the water sim), `resetNavigation()`, plus `initContext()` (GLObject GPU setup).

**End-to-end flow:**

1. **Kinect depth frames** arrive asynchronously on the camera driver thread. `camera->startStreaming(..., rawDepthFrameDispatcher)` fans each raw frame to `FrameFilter::receiveRawFrame()` and `HandExtractor::receiveRawFrame()`.
2. **FrameFilter** (own background thread): per-pixel running average over `numAveragingSlots` (default 30 ≈ 1 s at 30 fps) with mean/variance stats, valid-depth band rejection, stability/hysteresis, optional hole-filling. Emits float depth frames into a `Threads::TripleBuffer` (`filteredFrames`) and calls `Vrui::requestUpdate()` — the one real cross-thread channel into the render loop, properly synchronized upstream.
3. **DepthImageRenderer** (GPU): holds the filtered depth image as a texture-rectangle, knows `depthProjection` (depth-image space → 3D camera space), lens distortion, and the base plane. `renderElevation` runs the elevation shader into a float FBO — feeding both the water table's bathymetry and the contour-line texture.
4. **WaterTable2** (GPU shallow-water sim, the heavy compute; only constructed if `waterSpeed > 0`): integrates the Saint-Venant equations on a grid (default 640×480) with a 2nd-order MUSCL-Hancock / Runge-Kutta (Heun) scheme and minmod flux limiting, ping-ponging state through texture-rectangles (bathymetry, conserved quantities w/hu/hv, derivative, max-step-size). `updateBathymetry()` re-renders terrain when the depth version changes; `runSimulationStep()` returns the actual CFL-limited step. Hand-rain and tool water are injected per step via registered `AddWaterFunction` callbacks. The 5.1 quantity texture's `.gb` channels (hu, hv flux) are what the wake shader reads; divide by depth with an epsilon (wet/dry fronts NaN otherwise).
5. **SurfaceRenderer** (GPU final compositing): `renderSinglePass` assembles one GLSL program at runtime from fragment "function" shaders selected by feature flags — base elevation color via **ElevationColorMap** (GMT `.cpt` height→RGB 1D texture + `texturePlaneEq`), contour lines (sampled from a half-pixel-offset elevation texture), hill-shading, advected water color, optional dipping-bed overlay — **plus, in the live build, the authored chain: energy waves/halos → wake/lava water color → CrustField → Abyss creatures → reaction-diffusion overlay**. Shaders hot-reload via `IO::FileMonitor` (with a caveat — §7). Only the single-pass surface path is live; the two-pass shadowed path is `#if 0`.
6. **Projector output:** with `-fpv`, `display()` replaces the view projection with the calibrated `projectorTransform` (from `ProjectorMatrix.dat`, multiplied by the inverse modelview so lighting still works), registering rendered topography onto the physical sand.

**Calibration.** `BoxLayout.txt` gives the camera-space base-plane equation + 4 sandbox corners; the constructor builds `boxTransform` (camera→upright sandbox space) and applies the cm→terrain scale `sf = scale/100` (default 1:100). The standalone **CalibrateProjector** binary captures 3D↔2D tie points (Kinect `DiskExtractor` finds a CD target while the projector shows crosshairs), solves the homography via `Math::Matrix::jacobiIteration`, and writes 16 little-endian float64 values to `ProjectorMatrix.dat`.

**Tools (runtime Vrui plugins bound to input buttons).** GlobalWaterTool (flat sheet add/remove — keys 1/2 in the live config), LocalWaterTool, DEMTool, BathymetrySaverTool. **HandExtractor + FindBlobs** is the active rain mechanism: 8-connected blob detection + finger-corner "snake" tracing classifies splayed hands into a triple-buffered `HandList`; `Sandbox::addWater` renders a rain disk per hand. The fistbump pipeline and Hand Halos consume the same `HandList` (and the authored `fingerCount` exposure). `RainMaker.cpp/.h` is dead pre-2.0 code.

**Platform underneath.** Vrui supplies `GLObject`/`GLContextData` (per-GL-context GPU state — the idiom for every GPU resource here), the tool/factory plugin system, `Threads::TripleBuffer`, Geometry/Math, GLMotif GUI, IO (FileMonitor), Comm sockets, and a stdin **CommandDispatcher** (hold a writer on the FIFO or it sees EOF — §8). The Kinect package supplies `FrameSource`/`FrameBuffer`, `Projector2`, its own depth/color codecs, and per-serial `.dat` calibration loading.

---

## 4. The running build (`~/src/arsandbox-5.1`) — feature inventory

Chronological commit spine (all 2026-07-01/02, local, unpushed): `400d1af` world switcher → `47f5e16` synth stream → `9f653b0` fistbump review fixes → `e0d3184` Into the Deep design spec → `f518089` Phase 1 (nautical worlds + curation + arcade daemon) → `ac30fbc` CFL amortization → `9bf606e` wake/lava shaders → `9a7bc37` synth PRIME/`-slf` → `1c804eb` Phase 2 CrustField → `603da37` Hand Halos → `54cc0a0` synth hill scene → `7e44681`+`b39183b` Phase 3 abyss game → `e024fb3` keyboard tools + abyss synth scene + robustness → `5ef50bf` fidelity pass → `7a403a5`/`2055cdd` handoff doc + desktop launcher. **2026-07-03/05 wave:** `74ee9c3` mouse sand sculpting → `c37db72`+`b0ea921` letter-key tool bindings (P/B then unbound) → `43267fb`+`170d67f` no-automatic-water + demo settle-drain → `e257ae6` looping demo (**last commit pushed to `fork`**) → `106abba` RD port → `877a77d` RD auto-seed + living-tissue palette → `327cf2e` Deep Hunt design spec → `1fa273a` RD/colormap/ramp live-tuning → `c47b133`+`642f862` Deep Hunt Phases 1–4 → `bb5d788` RD terrain-disturbance reseed (landed mid-verification). The full handoff narrative lives in `~/src/arsandbox-5.1/docs/INTO-THE-DEEP-HANDOFF.md`; design specs in `docs/superpowers/specs/`.

### (a) Fistbump energy-wave (ported from 2.8, review-hardened)

The 2.8-designed feature (§9b) ported to the 5.1 base, compiled, and proven running. `9f653b0` applied **23 verified fixes** from an adversarial review round: false-positive gates (so casual hand motion doesn't trigger), correct `sf` scaling of geometric parameters, and robustness cleanups. The fidelity pass gave waves a **wave-packet profile** — asymmetric crest (sharp leading edge, long tail), trailing secondary crest, expansion-driven crest glitter, faint luminous wake inside the ring. Tunables in `etc/SARndbox.cfg`: `fistBumpEnabled`, `fistMinConfidence` (0 = trigger on any two hands, the reliable fallback), `fistMinClosingSpeed`, `fistContactDistFactor`, `fistCooldown`/`fistCooldownRadius`, `fistHandMatchDist`, `fistMaxFingers`, `fistMaxStrengthSpeed`, `handFistMinArea`/`handFistMaxArea`/`handFistRoundness`, `handMinBlobSize`/`handMaxBlobSize`, `handMaxDepthDist`, and **`handMaxFgDepth` — must be set to the raw sand depth on real hardware or fists won't segment**. Wave look/physics: `waveBaseAmplitude`, `waveColor`, `waveLifetime`, `waveMaxActive`, `waveMaxRadius`, `waveRingWidth`, `waveSpeed`, `waveWaterStrength`.

### (b) Hand Halos (`603da37`)

Per-hand glow rings so users see the sandbox is tracking them. They fill the **spare** slots of the shockwave uniform pool (`kMaxShockwaves = 8`) after real bump waves — priority: bump waves > halos — and live only in the shader pool (`addShockwaveWater` iterates the manager, so halos never inject water). Per track: skip `lost || matchedFrames<2`; origin `bt.inverseTransform(center)`; width `radius*1.2`; color from a 6-entry palette by `id%6`; amplitude 0.35. Adds **no** shader uniforms (doesn't move the lockstep count). Cfg: `handHalos` (default true). Halos inherit the wave-packet profile.

### (c) Worlds, curation, and the nautical preset pack (`f518089`, Phase 1 — pure config/scripts, no C++)

Thirteen worlds, `id|script|theme|label` in `etc/worlds.catalog` (never delete entries):

- **Classic**: Default (`bin/default-world.sh`, added 2026-07-06) — the stock SARndbox look (`HeightColorMap.cpt`, blue water, upstream defaults). Because worlds only override each other's knobs, it explicitly resets *everything* any world script touches, including `waterAttenuation 0.9921875` (=127/128 upstream default), which lava-world/volcanic-inferno set and nothing else restored.
- **Nautical descent** (the festival lineup, shallow→deep): Coral Lagoon, Kelp Forest, Twilight Zone, **Bioluminescence** (showpiece), Hydrothermal Vents, The Abyss.
- **Fantasy** (the originals): Neon, Arctic Crystal, Alien Toxic, Volcanic Inferno, Inverted Neon — plus **Lava World** (`bin/lava-world.sh`, registered in the catalog 2026-07-06; it had been in `worlds.list` but unmanageable by id).

Each `bin/<world>.sh` sends a full theme over the control pipe: `colorMap` (its `.cpt` in `etc/`), `waterColor`/`waterReflectionColor`, `useContourLines`/`contourLineSpacing`, `colorCycle`, `waterSpeed`, `rainStrength`, and (since 2026-07-06) a final `worldLabel <label>` that flashes the world's name on the sand (§4o). Since 2026-07-07 (user rule) **contour lines are ON in every rotation world except Lava World** (spacings: Default 0.75, Coral 4, Kelp/Twilight/Vents/Neon 5, Bioluminescence 6, Abyss 10 cm; Neon's script now sets contours explicitly instead of inheriting). `bin/lava-world.sh` additionally exercises the Living Lava water mode (red-dominant `waterColor` is the gate — see (e)). Extra standalone colormaps in `etc/`: ClassicRainbow, NeonRainbow, NebulaRealm (PastelRainbow removed 2026-07-11 at user request; NeonRainbow is generated by `tools/make-palettes.py` and used by `bin/neon.sh`).

**Curation:** `etc/playlists/{nautical,fantasy,all}.playlist`; `bin/curate-worlds.sh list|use <playlist>|set <id>…|add|remove|active|reset` builds the active `etc/worlds.list` (default rotation since 2026-07-06 = 9 worlds: **Default → the 6-world nautical descent → Lava World → Neon**, mirrored in `worlds.list.bak` for `reset`; `worlds.list.bak`/`.prev` are local-only via `.git/info/exclude`). `bin/next-world.sh`/`previous-world.sh` cycle whatever is curated (index in `/tmp/arsandbox-current-world`). **`bin/` is gitignored — new scripts need `git add -f`.**

### (d) Color system: OKLCH palettes + luma-preserving color cycle (`5ef50bf`)

- **`tools/make-palettes.py`** (deterministic, stdlib-only OKLCH→sRGB) generates all six nautical `.cpt` files on one documented system: a shared 11-anchor lightness spine (deep zones L≈0.15 — deliberately under the creature overlay's darkness gate; shoreline mid; peaks near-white), per-world hues under a declared harmony rule, chroma-reduction gamut clipping. Matching `waterColor`/`waterReflectionColor` are written into the six world scripts. **Regenerate with `python3 tools/make-palettes.py` — never hand-edit those `.cpt` files.** 2026-07-07 (user rule: **every world must read ≥4 distinct colours**): the single primary→accent hue journey became a **five-station hue ladder** — deep (primary) → mid-water (`mid_hue`) → shoreline (`shore_hue`) → glow (accent/`glow_hue`) → peak (`peak_hue`), each with its own chroma knob (`c_mid` added), and peaks now **arrive at their destination hue by +8 cm** instead of only at the washed-out summit (this is what finally makes Bioluminescence's magenta band read). Harmony contract and water colors unchanged.
- **Color cycling** (`ElevationColorMap`): the old circular entry shift (which periodically dragged bright top-of-map colors onto the deep zones) was replaced with a **luma-preserving hue rotation** (SVG hueRotate matrix, Rec.709) — dark stays dark, harmony offsets survive. Rate = `speed/100` rev/s. Pipe: `colorCycle <enable> [speed]`.

### (e) Bioluminescent Wake + Living Lava (`9bf606e`, upgraded in `5ef50bf`)

In `share/Shaders/SurfaceAddWaterColor.fs` (hot-reloads; no new uniforms). Moving water glows toward the reflection color with an animated simplex-noise sparkle — velocity-driven (reads the hu/hv flux channels), no-op when still. Fidelity adds: a fine second sparkle octave, speed-driven whitening toward a hot core, flow-sheared streaky foam. A **red-dominant `waterColor` switches water into lava mode**: dark crust + incandescent cracks, breathing cracks (~0.8 Hz spatial-phase throb), ember sparks on dark crust, an incandescent shore rim. Budget discipline: +1 snoise call max per upgrade. This *is* the bioluminescence for the nautical theme — CrustField adds only the stateful piece the wake can't do.

### (f) CrustField "sparkling crustaceans" (`1c804eb`, Phase 2; upgraded in `5ef50bf`)

A small GPU ping-pong field (cloned from the Living Reef `GrowthTable` idiom) that grows **bioluminescent crust where terrain sits in an elevation band and stays undisturbed**, and dies back where sand is reshaped (re-establishing slowly).

- `CrustField.{h,cpp}`: `GLObject`; two `GL_TEXTURE_RECTANGLE_ARB` RGBA32F ping-pong textures on one FBO; update `Shader`; reads WaterTable2 bathymetry/quantity **read-only** via `TextureTracker`; `reset()` via `resetVersion`+`glClear`. State packing: R = bloom [0,1], G = stability timer [0,1], B = bathymetry EMA (cm) for disturbance detection, A unused.
- Shaders: `CrustFieldShader.vs` (passthrough NDC), `CrustUpdateShader.fs` (rules: 4-tap vertex-centered bathymetry average; `disturbance = |b − ema|` with slow EMA; band gate via smoothstep around `bandCenter±halfWidth`; disturbance knocks `timer=0, bloom*=0.5`, otherwise timer accrues over `bloomTime` and bloom eases toward `bandGate·smoothstep(0.25,1,timer)`), `SurfaceAddCrust.fs` (additive cyan-green sparkle composite — fidelity adds growth-front glow via a 4-tap bloom gradient so advancing colony edges burn brighter, 3-scale layered sparkle, hash hue variation + fresh-growth whitening).
- Integration: injected after `addWaterColor`; `crustSampler` registered in the water uniform block (**`setNumUniforms` 27→28**); stepped in `display()` after the water substep loop; constructed in the `waterSpeed>0` block. Tuning knobs: cfg `crustEnabled`/`crustBandCenter`/`crustBandWidth`(12 cm)/`crustBloomTime`(4 s)/`crustDisturbThreshold`(0.3 cm) — cm values `sf`-scaled at load; in-shader color `vec3(0.1,1.0,0.75)` and `*0.8` emissive; in the ctor `emaAlpha`(0.05), `numStepsPerFrame`(1).

### (g) Into the Deep Phase 3 — the whale-vs-kraken abyss game (`7e44681`, `b39183b`, `e024fb3`, `5ef50bf`)

Design (spec `docs/superpowers/specs/2026-07-02-into-the-deep-design.md`): sperm whale vs giant squid (kraken) silhouettes live on the dark deep water; a **fixed virtual sea level** defines `navigable(cell) = terrainElevation < seaLevel − whaleDraft`, so the crowd digs channels that let the whale descend to the kraken's lair; the fight is player-influenced (whale strength = channel bottleneck + descent quality; kraken = lair depth + enclosure; small seeded drama-RNG); the loser respawns.

- **`NavField.{h,cpp}`** — 128×96 CPU nav grid: multi-source Dijkstra flood from kraken cells (8-connected); steepest-descent gradient steering; two-pass "dig here" frontier hint (whale-component BFS then frontier scan, traversal-order independent). Review fix: `getGradient` early-outs with zero motion at `dist==0` (a kraken seed cell would otherwise steer *away*).
- **`AbyssGame.{h,cpp}`** — whales WANDER/DESCEND/DIG_HINT/ENGAGE/FIGHT/RESPAWN, krakens LURK/REVEALED/FIGHT/RESPAWN; species-aware populate/repartition (mid-game `spawnWhale` is safe); flood recomputed only when kraken source cells change; creatures idle until terrain first arrives (no instant-fight from fallback spawns); spawn jitter clamped to navigable cells. Fidelity: fights are **circling duels** with ramping orbit speed and 2–3 lunges synced to `fightFlash` spikes, a winner victory lap, whale tail-slap and kraken tentacle-flare idle events, DIG_HINT nose-bump oscillation. Tuning constants at the top of the `.cpp`.
- **`share/Shaders/SurfaceAddAbyss.fs`** (GLSL 1.20) — oriented 2D SDF silhouettes: sperm whale (swaying capsule + crescent fluke, dorsal hump/peduncle/pectoral fin, periodic blowhole glint, banking body roll, bioluminescent trailing wake) and kraken (ellipse mantle + 8-arm polar tentacle field with two-frequency writhe, glowing eye spots, ink aura during fights); pulsing white fight flash with 3 slash-arc glints; **darkness gate** (luma smoothstep, rebased 0.5→0.8 for water-lifted brightness) so creatures only read over dark zones; per-creature squared-distance early-out.
- **Integration:** creature uniforms registered after `crustSampler` (**`setNumUniforms` 28→31**, lockstep verified by adversarial review); the main fragment unit declares its own `varying vec2 waterTexCoord`. Terrain reaches the CPU via the GridRequest bathymetry read-back at 4 Hz; the Sandbox dtor drains any in-flight read-back (use-after-free fix, `b39183b`); fight strikes fire a `waveBurst` sonar ping. Cfg: `abyssGame`(on), `abyssSeaLevel`(0), `abyssWhaleDraft`(2), `abyssNumWhales`/`abyssNumKrakens`(1), `abyssCreatureSize`(22).
- **Validated on the synth abyss scene:** runtime GLSL clean; whale visible **through the real darkness gate** with its trail; fight flash + slash arcs captured on screen; deep zones stay dark across a full hue-cycle revolution; `abyssSeaLevel 12 2` re-homed creatures live. Still unseen anywhere: the molten lava look under lava/inferno colormaps and the fight ORBIT motion (only flash/slashes frozen in stills; orbit is code-reviewed + compiled). **As of 2026-07-05 this game is evolving in place into the Deep Hunt ecosystem — §4n.**

### (h) Water-sim performance: CFL amortization (`ac30fbc`)

Ground truth: the shallow-water sim is 100% GPU fragment work — what read as CPU load was the render thread blocking in up to 30 per-sub-step 1×1 `glReadPixels` CFL readbacks per frame, which Mesa busy-waits through. **Fix:** the first sub-step of a frame measures the CFL step size; the rest run forced at `0.8*dt0`. Toggle: cfg `waterAmortizeCfl` (default true; set false for A/B). **Measured** (synth stream, first 150 idle frames skipped): baseline median **20.0 ms** / p95 23.4 / mean 5.75 steps → amortized median **3.2 ms** / p95 4.0 / mean 6.8 steps — **~6×**. Cheap extra lever: `waterMaxSteps 30→10` via the pipe (slightly viscous water, zero code). **Dead end (structural):** NVIDIA PRIME offload (`SANDBOX_GPU=nvidia`) cannot work on the current display — it's Xwayland (server GLX = Mesa, 0 xrandr providers); `__NV_PRIME_RENDER_OFFLOAD` needs real Xorg + the NVIDIA GLX module. The RTX 3050 idles; **iGPU + amortization is the operative config.** Also fixed here: a *stock* Mesa-strictness bug — `share/Shaders/Water2WaterUpdateShader.fs` assigned to the read-only uniform `snowMelt` (now a local).

### (i) Input surfaces: control pipe, arcade buttons, keyboard, launcher

- **Control pipe** (`-cp bin/pipe.fifo`): full command reference in §5. New authored commands beyond the ported set: `addWater <delta>` (global faucet/drain via an `addGlobalWater` render fn; rate clamped ±3) and `waveBurst [strength]` (spawns a fistbump shockwave at the domain center — doubles as the sonar ping).
- **Arcade daemon** (`f518089`): the buttons are a DragonRise USB encoder = joystick at `/dev/input/js0`. `bin/arcade-buttons.py` (stdlib-only raw joydev reader, no sudo, robust to unplug; `--selftest` passes 15/15 without hardware) maps 7 buttons → next/prev world, `addWater ±step`, colorCycle faster/slower (stateful speed, off below a floor), `waveBurst`. `bin/capture-buttons.py` prints button numbers as pressed; **`bin/arcade-map.json` is still a placeholder — the physical button→number mapping has never been captured** (js0 absent so far). Docs: `bin/README-arcade.md`, `bin/README-worlds.md`.
- **Keyboard** (`e024fb3`, extended by `c37db72`/`b0ea921`/`74ee9c3`/`106abba`): Vrui event tools in the per-app config `etc/vrui-app-SARndbox.cfg`. Numbers: **1/2** global rain/dry, **3/4** prev/next world, **5/6** color-cycle slower/faster, **7** waveBurst (visual-only since `43267fb`), **8** spawnWhale, **9** spawnKraken, **0** abyssReset. Letters: **z** seed reaction (`106abba`), **e/x** sculpt raise/excavate (`74ee9c3`), **t/g** roughness/absorption grids, **r/f** local rain/dry (`c37db72`). Pause (P) and bathymetry-save (B) were bound then deliberately unbound (`b0ea921`). Event-tool registration order (`Sandbox.cpp:1577-1593`): Pause=0 … SeedReaction=11 — see the shared-config gotcha in §7.
- **Desktop launcher** (`2055cdd`): a wrapper to launch the synthetic abyss demo from the desktop.

### (j) Synthetic Kinect stream + test tooling (`47f5e16`, `9a7bc37`, `54cc0a0`, `e024fb3`)

`tools/synth-kinect.cpp` generates a depth(+color) stream file that SARndbox plays back — **the whole stack runs with no Kinect and no calibration**. Two scenes: `ramp` (default; shallow-grade hill with small PEAK overshoot + EDGE blue rim) and `abyss` (shelf/ridge/deep basin with a channel that digs itself open at t=20–30 s, purpose-built to exercise DIG_HINT→DESCEND→ENGAGE→FIGHT). `SYNTH_SCENE=abyss tools/run-synth.sh`; each scene keeps its own stream files; `regen N` forces a fresh N-second stream. `run-synth.sh` passes `-slf tools/synth-boxlayout.txt`, so it **no longer clobbers `etc/BoxLayout.txt`** (the old warning is obsolete since `9a7bc37`). A `pipe-keepalive` holds a writer on `bin/pipe.fifo` so Vrui's CommandDispatcher never sees EOF. `tools/verify-synth.cpp` is a standalone depth-stream checker. Raw-color-path format trick (avoiding ColorFrameWriter/Theora) documented in memory (`synthetic-kinect-stream`). Benchmarking: `SARNDBOX_BENCH=1` prints one `BENCH frame=N ms=X steps=N leftover=X` line per frame to stderr — recipe: `SARNDBOX_BENCH=1 tools/run-synth.sh 2>/tmp/bench.log`, drive identical load via the pipe (`addWater 0.8`, three spaced `waveBurst 1.0`), take median+p95 skipping ~150 startup frames. **2026-07-05 state:** `run-synth.sh` carries an uncommitted fix opening the FIFO keepalive read-write (`<>` instead of `>`) so it can't lose the open race and EOF the dispatcher; `1fa273a` regraded the ramp scene to a steady +25→−30 cm slope (2/3 land, 1/3 water); the abyss scene's regenerated stream cache (`tools/synth-abyss.{depth,color}`, the `.depth` ~876 MB) is untracked and **not gitignored**.

### (k) Mouse sand sculpting (`74ee9c3`)

`SandSculptTool` (Vrui tool; mouse keys **e** raise / **x** excavate) writes Gaussian dabs (σ = radius/1.5, 2.5σ support) into a persistent per-pixel `sculptOffsets` layer that `frame()` adds to every filtered depth frame *before* `DepthImageRenderer` sees it — so colormap, contours, water, crust, and creature nav all treat sculpted terrain as physically real. Offsets are clamped into FrameFilter's mirrored valid-elevation planes (sculpting can't punch holes past the colormap range). Cfg: `sandBrushRadius` (6 cm), `sandBrushRate` (10 cm/s), both `sf`-scaled. Pipe: `sculptAt <px> <py> <deltaCm> [radiusCm]` and `sculptReset` (the cm conversion currently reuses `crustCmScale` — numerically the same `sf`).

### (l) No-automatic-water rule + festival demo loop (`43267fb`, `170d67f`, `e257ae6`)

Hard product rule: **the app never adds water by itself.** Implemented as `waveWaterStrength 0.1→0.0` in `etc/SARndbox.cfg` — every fistbump wave, `waveBurst`, and sonar ping is now a purely visual ring (the injection code path is intact, multiplied to zero); water only enters via keys 1/2/r/f and the water tools. `tools/desktop-synth-demo.sh` became the unattended festival loop: 10-minute synth-abyss cycles (`while :` around launch + world switch + drain), relaunched indefinitely; a cycle that exits in under 60 s (Esc / startup failure) breaks the loop. Each cycle drains startup slosh with an `addWater -3` … 12 s … `addWater 3` bracket — note `addWater` is *additive* to the persistent `globalWaterRate` (clamped ±3), so the bracket nets back to zero rate.

### (m) Reaction-diffusion festival mode (`106abba`, `877a77d`, `1fa273a`)

The §6a Gray-Scott overlay ported into this build (`ReactionField.{h,cpp}` + 3 shaders) and made self-running: `rdAutoSeed` drops `rdAutoSeedCount` (default 5, capped 16) seeds at startup plus one ambient reseed per `rdAutoSeedIntervalSec` (12 s); key **z**, the no-arg `rdSeed` pipe verb, and auto-seed all share `ReactionField::seedRandom()`. Coloring diverged from the rd tree: an IQ cosine palette (`rdPalette(t)`) driven by density + edge gradient ("living tissue"), not the slate/white two-tone. `1fa273a` retuned live on synth: U-shaped kill-rate anchors across elevation, explicit Du/Dv 0.50/0.25 (the shader header comment still claims 1.0/0.5 — stale), `rdElevMin/Max 0/25 cm`, and a retuned `etc/HeightColorMap.cpt` (green sea level, full-spectrum land, white peaks). Integration: `reactionSampler` registered/uploaded **last, after the abyss creature uniforms**; `setNumUniforms` stays **31** (widest registered path is now 30 — one slot of headroom left). Also gates the per-frame "Ran out of time" stdout spam behind `SARNDBOX_WATER_OVERRUN`. **Port gap:** this copy branched before the rd tree's `1a91887` hardening and is missing the FBO-completeness throw, the update-pass GL_NEAREST re-assert, and the `rdSeed` coordinate clamp+warn (§12).

### (n) Deep Hunt ecosystem (spec `327cf2e`; Phases 1–4 `c47b133`, `642f862`)

Design (spec `docs/superpowers/specs/2026-07-05-deep-hunt-ecosystem-design.md`): evolve §4g's whale-vs-kraken duel into a depth-driven ecosystem on the same Creature/NavField/SDF pipeline — the kraken reskinned as a **squid school**. Squids dwell in the deepest navigable water; target population = deep-cell count (`terrainHint` below `squidDepthThreshold`, default −12 cm) / `cellsPerSquid`, capped at 5 (`maxCreatures` 6 minus the whale); no deep water → no squids. One **blue whale** patrols near-surface wet cells and every 2–3 min telegraphs a surface spout, dives via the nav gradient to the nearest squid, **always wins** (`huntEscapeChance` exists, default 0), and returns with a victory lap; an unreachable target (crowd walled off the deep) aborts and retries next cycle. A caught squid ink-puffs and respawns after 2–3 min only if deep water still exists. Phase 4 rendering: whale scaled 1.5× with a saturated-blue rim, squid 0.85× with a long torpedo mantle and 0.98-length tentacles. **Remaining (per `c47b133`):** the RD coupling — a `ReactionField::wipe(cx,cy,r)` cleared by whale-catch/waveBurst shockwaves so patterns locally erase and regrow — plus cfg/pipe knobs for the squid parameters, then synth validation.

### (o) World-name overlay (`worldLabel`, 2026-07-06)

New control-pipe command `worldLabel <text…>` (remaining tokens joined; no args = hide): projects the text in the **top-right corner of the sandbox for 7 s**, letters ~1 inch tall, cycling 6 high-contrast fg/bg palettes (white/black, black/yellow, yellow/navy, black/white, cyan/black, magenta/black) every 0.6 s so the name reads over any colormap. Every world script sends it last, so the name fires on any switch path (buttons, shell, curation).

- Implementation (`Sandbox.{h,cpp}`): Vrui `GLFont("HelveticaBoldUpright")` + one `GLLabel` member. `GLLabel::draw()` bakes only glyph coverage into its texture — foreground is a shader uniform, background a vertex color — so the palette cycle (driven in `frame()`, which also `scheduleUpdate`s while active) costs no texture re-uploads. Font height `3.5*sf`, margin `2*sf`, `0.5*sf` above the base plane (cm × sandbox scale factor → true physical size).
- Placement: at startup the base-plane corners are run through `boxTransform` to get box-local half-extents; the label anchors at (+x,+y) minus margins. `display()` draws it after the water pass with depth test off, loading the same `projection` the surface renderer uses (the calibrated projector transform on `-fpv` windows) × `modelviewNavigational` × `boxTransform⁻¹` — lighting is force-disabled around the draw (with `GLLightTracker` re-syncs) so colors stay full-contrast. If the font fails to load, the command warns once and no-ops.
- Validated 2026-07-06 on the synth sensor: command → label → palette cycling → 7 s expiry all confirmed by screenshot; placement math verified numerically. **Caveat:** the synth desktop view can't show the box's top-right corner (the synthetic camera FOV is smaller than the synth box layout), so the corner anchor was verified at box-center + by NDC math; first on-projector look still pending.

---

## 5. Runtime interface reference (the 5.1 build)

### Control-pipe commands (write lines to `bin/pipe.fifo`; verified against `Sandbox.cpp` 2026-07-06)

| Group | Commands |
|---|---|
| Color / look | `colorMap <name>` · `colorCycle <0\|1> [speed]` · `useContourLines <0\|1>` · `contourLineSpacing <cm>` · `heightMapPlane <a b c d>` |
| Overlay | `worldLabel <text…>` (world name top-right for 7 s, ~1-inch letters, 6 cycling high-contrast palettes; no args = hide — §4o) |
| Water physics | `waterSpeed <v>` · `waterMaxSteps <n>` · `waterAttenuation <v>` · `waterAbsorption <v>` · `waterRoughness <v>` · `waterMode <traditional\|engineering>` · `evaporationRate <v>` · `rainStrength <v>` · `snowLine <cm>` · `snowMelt <v>` |
| Water look | `waterColor <r g b>` · `waterReflectionColor <r g b>` |
| Direct water | `addWater <delta>` (global faucet/drain, clamped ±3) · `waveBurst [strength]` (center shockwave / sonar ping) |
| Geology | `dippingBed <a b c d>` · `foldedDippingBed <…>` · `dippingBedThickness <v>` |
| CrustField | `crust on\|off` · `crustReset` · `crustBand <centerCm> <widthCm>` · `crustBloomTime <sec>` · `crustDisturb <cm>` |
| Abyss game | `abyss on\|off` · `abyssReset` · `abyssSeaLevel <cm> [draftCm]` · `spawnWhale` · `spawnKraken` |
| Easter eggs | `eggs on\|off` (enable/disable every egg predicate at once) · `eggs on\|off <id>` (enable/disable a single egg predicate by id, 0-4, out-of-range silently ignored) · `eggs only <id>` (enable exactly that egg predicate, disable the rest) · `eggStatus` (logs each egg's lifecycle state — armed/cooldown/waiting-clear/holding/disabled — for Volcano/TwinPeaks/Lagoon/Flat/DeepDig) · `eggFire <0-4>` (manually dispatches an egg's payoff by id, bypassing the predicate/lifecycle, for testing) — cfg knobs (`eggsEnabled eggScanInterval eggCraterRimRadius eggCraterMinDepth eggCraterMinRelief eggDeepDigThreshold eggFlatHold`) are documented commented-out in `etc/SARndbox.cfg`; `eggsEnabled` defaults to **false** (eggs are opt-in — the engine/buffers stay null and the feature is fully inert until a cfg or pipe command turns it on). |
| Sculpting | `sculptAt <px> <py> <deltaCm> [radiusCm]` · `sculptReset` |
| Reaction-diffusion | `rd <on\|off>` (freeze; last pattern stays — use `rdClear` to wipe) · `rdSeed [x y [r]]` (no args = random interior spot; **explicit coords are passed unchecked in this build** — the clamp+warn from `1a91887` is rd-tree only) · `rdClear` · `rdRange <lowCm> <highCm>` (rejects hi ≤ lo) · `rdSpeed <substeps>` (clamped 1–64). All rd\* verbs are silent no-ops when the water sim is off (`waterSpeed<=0` → `reactionField` never constructed). |

Transport: every frame one non-blocking `read()` of ≤1023 bytes → **pace multi-command scripts** (the world scripts do); a cross-frame accumulator is still an open hardening item (§11 Medium).

### Config keys (`etc/SARndbox.cfg`, authored additions)

Fistbump: `fistBumpEnabled fistMinConfidence fistMinClosingSpeed fistContactDistFactor fistCooldown fistCooldownRadius fistHandMatchDist fistMaxFingers fistMaxStrengthSpeed handFistMinArea handFistMaxArea handFistRoundness handMinBlobSize handMaxBlobSize handMaxDepthDist handMaxFgDepth` · waves: `waveBaseAmplitude waveColor waveLifetime waveMaxActive waveMaxRadius waveRingWidth waveSpeed waveWaterStrength` (**0.0 by product rule since `43267fb`** — §4l) · halos: `handHalos` · water perf: `waterAmortizeCfl` · crust: `crustEnabled crustBandCenter crustBandWidth crustBloomTime crustDisturbThreshold` · abyss: `abyssGame abyssSeaLevel abyssWhaleDraft abyssNumWhales abyssNumKrakens abyssCreatureSize` · sculpt: `sandBrushRadius sandBrushRate` · reaction-diffusion: `rdEnabled rdStepsPerFrame rdElevMin rdElevMax rdAutoSeed rdAutoSeedCount rdAutoSeedIntervalSec` (5.1 defaults 0/25 cm; the rd worktree uses 8/24 and has no auto-seed keys). cm-valued keys are `sf`-scaled at load.

### Build / run / test

```bash
# Build (path MUST be space-free)
cd ~/src/arsandbox-5.1
make config && make -j"$(nproc)" VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make

# No hardware (synthetic stream, windowed on :0; Esc quits, F11 fullscreen)
tools/run-synth.sh                    # ramp scene
SYNTH_SCENE=abyss tools/run-synth.sh  # abyss game scene
tools/run-synth.sh regen 120          # force-regenerate a 120 s stream

# Live Kinect v2 + projector
LD_LIBRARY_PATH=/usr/local/lib DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/1000 \
  XAUTHORITY="$(ls /run/user/1000/.mutter-Xwaylandauth.* | head -1)" \
  ./bin/SARndbox -uhm -cp bin/pipe.fifo    # add -fpv after projector calibration

# Bench
SARNDBOX_BENCH=1 tools/run-synth.sh 2>/tmp/bench.log

# Unattended looping festival demo (10-min cycles; an exit under 60 s quits the loop)
tools/desktop-synth-demo.sh

# Per-frame "Ran out of time" water-overrun spam is silenced unless:
SARNDBOX_WATER_OVERRUN=1 tools/run-synth.sh
```

**Always pass `-uhm`** (loads the elevation colormap; without it the surface renders black). The wake, crust, creature, and reaction overlays composite only in the flat surface-water shading path (`renderWaterSurface=false`) — the mode all presets use — not in the separate 3D `WaterRenderer` mode.

---

## 5a. 2026-07 feature wave reference (Shadertoy toys · ecosystem couplings · worlds · buttons)

Documented 2026-07-10 from the merged code (branch `feat/shadertoy-adapter` unified with the eggs/auto-cycle stream at `8376d8c`). Source of truth is code and shipped scripts, not handoff notes.

### ShadertoyAdapter overlay

`ShadertoyAdapter.{h,cpp}` renders local Shadertoy-style fragment files into an offscreen `GL_TEXTURE_2D`, default `640x480`, then `SurfaceAddShadertoy.fs` composites that texture in `SurfaceRenderer.cpp` after water coloring and before crust/abyss/reaction/physarum overlays. The surface composite samples by water-grid coordinates, keys mostly-black toy output by luminance (`smoothstep(0.02,0.20,luminance)`), then applies opacity and blend mode.

Architecture:

- Offscreen pass: `share/Shaders/ShadertoyFullscreen.vs` + generated wrapper around `share/Shaders/Shadertoys/<stem>.fs`.
- Output storage: two RGBA8 2D textures, ping-ponged; `iChannel3 previous` samples the previous completed output.
- Surface pass: `share/Shaders/SurfaceAddShadertoy.fs`; UV = `waterTexCoord / waterTable->getSize()`.
- Compile failure semantics: a failed `toyLoad`/`toyReload` logs the compile/load error and keeps the previous valid shader program in that GL context. If there was no prior valid shader, rendering is skipped and the surface sampler binds black.

Shadertoy uniforms provided by the wrapper:

```text
iResolution, iTime, iTimeDelta, iFrameRate, iFrame, iMouse, iDate, iSampleRate=44100
iChannelTime[4], iChannelResolution[4], iChannel0..3, sandboxParams0
```

Channel sources: `none` (black 1x1), `noise` (256x256 repeat RGBA8 hash), `bathymetry` (elevation normalized over `shadertoyElevMin..Max`), `water` (R = depth / `shadertoyWaterMaxDepth`; G/B = flow centered 0.5, scaled by `shadertoyWaterFlowScale`), `previous` (prior toy frame), `reaction`/`physarum` (parsed, not bridged in v1 — warn once, bind black).

Default channel contract used by shipped presets:

```text
iChannel0 = noise · iChannel1 = elevation · iChannel2 = water depth+flow · iChannel3 = previous/feedback
```

Config keys read in `Sandbox.cpp`:

```text
shadertoyEnabled false
shadertoyShader Template
shadertoyWidth 640          # 0 coerced to 640
shadertoyHeight 480         # 0 coerced to 480
shadertoyOpacity 0.65       # runtime setter clamps 0..1
shadertoyBlend screen       # add|screen|mix|multiply|portal; unknown -> screen
shadertoyMouse center       # center|cursor|hand|fist; unknown -> center
shadertoyChannel0 noise
shadertoyChannel1 bathymetry
shadertoyChannel2 none      # curated cfg uses water
shadertoyChannel3 none      # curated cfg uses previous
shadertoyMaskLow 0.0        # read and discarded; no adapter state
shadertoyMaskHigh 1.0       # read and discarded
shadertoyEvery 1            # clamp 1..30
shadertoyElevMin -10.0      # cm, scaled by sandbox sf
shadertoyElevMax 15.0       # cm, scaled by sandbox sf
shadertoyWaterMaxDepth 1.0  # cm, scaled by sandbox sf
shadertoyWaterFlowScale 1.0 # scaled by sandbox sf
```

Control-pipe commands:

```text
toy on|off
toyLoad <stem>                 # stem: [A-Za-z0-9_.-]+, no leading ".."; resolves share/Shaders/Shadertoys/<stem>.fs
toyReload
toyOpacity <0..1>
toyBlend add|screen|mix|multiply|portal
toyMouse center|cursor|hand|fist
toyChannel <0..3> none|noise|bathymetry|water|reaction|physarum|previous
toyMask <low> <high>           # exists but prints "not supported in v1"
toyEvery <1..30>
```

Mouse modes:

- `center`: live; `iMouse` pinned to the render-target center.
- `hand`: live with hand tracking; averages non-lost tracks (`matchedFrames>=2`) to toy pixels each frame; no hands = hold previous.
- `fist`: event-driven; accepted fistbump/waveBurst/keyboard-wave events write the impact position into `iMouse` (requires `fistBumpEnabled` + water table).
- `cursor`: parsed but stubbed.

Writing new toys: `share/Shaders/Shadertoys/<stem>.fs`, define ONLY `mainImage(out vec4, in vec2)`, GLSL 1.20 style (`texture2D`, no `main()`, no `precision` — the preprocessor strips precision lines), normalized channel UVs, attribution header for adapted work.

Shipped toys: `Template` (iMouse rings), `ContourFlow` (terrain iso-bands + steep-face rim), `HexCrystal` (elevation/slope hex lattice), `WarpMarble` (terrain-bent warped veins), `OrbitTrap` (iterated filaments), `GalaxyBasin` (basins become galaxies), `AuroraCrown` (ridgeline aurora), `VoidPortal` (deep-dig portals), `EmberStorm` (feedback embers off peaks), `StormLattice` (ridge lightning + afterglow), `MercuryFlow` (flow-advected liquid-metal water).

### Physarum, reaction, and crust couplings

The living ecosystem joins the GPU Gray-Scott reaction field, the CPU Physarum agent field, and the GPU crust bloom; all couplings are opt-in runtime weights.

```text
rdTrailFeed <w>            # Physarum trail -> Gray-Scott feed F (signed); clamp -0.05..0.05, default 0
rdGraze <r>                # trail suppresses activator V: v=max(v-r*trail*v,0); clamp 0..0.25, default 0
rdSnapshotEvery <n>        # CPU V-snapshot cadence (runSteps calls); clamp 1..60, default 8
physarumSense <w>          # reaction V steers agents: senseAt += 0.6*w*V; clamp -4..4, default 0
physarumCrustSuppress <w>  # alias crustSuppress; default 1.0 — agents avoid/flee crust bloom, deposit scaled by 1-clamp(w*bloom,0,1)
crustSlimeSuppress <w>     # reverse coupling: slime texture suppresses crust growth; cfg default 1.5
physarumPreset [<0-3>]     # cycle/jump slime personality: {agents, sensorAngle/Dist, turn, speed, deposit, decay, diffuse}
                           #  0: 120k 0.50/5.0  3.0  5.0 1.4 0.30 0.90    1: 50k 0.35/9.0 1.2 7.0 0.7 0.90 0.20
                           #  2:  80k 0.90/3.0  3.5  3.0 1.6 0.35 1.20    3: 100k 1.20/12 5.0 10  0.5 1.40 0.25
physarumColor|slimeColor <yR yG yB mR mG mB>   # young/mature trail colors, clamped 0..1
```

The reaction shader samples the trail texture only when a weight is non-zero (bit-identical sim at zeros). `ReactionField` reads back RGBA32F state every `snapshotEvery` runs, downsampled 4x, for CPU sensing. Crust bloom R is read back on `physarumWaterReadbackInterval` (0.25 s) cadence; agents standing on bloom > 0.6 relocate when suppression is active.

### Worlds and rotation

World scripts (`bin/*.sh`) send pipe commands through `bin/world-lib.sh`; each starts with `world_reset`. The curated rotation (`etc/worlds.list`, state in `/tmp/arsandbox-current-world`, relative entries resolved under the repo root):

```text
1 vanilla-default (Classic: everything off)   5 lava-world
2 abyss                                       6 bioluminescence
3 alist-1-mercury-default (Liquid Mercury)    7 arctic-crystal-world
4 coral-lagoon                                8 twilight-zone
```

- `water_profile` arg 11 is an evaporation MAGNITUDE: world-lib always sends `evaporationRate -<magnitude>` (positive evaporationRate is a water deposit; scripts must never add water — product rule).
- `reaction_profile` = 9 body/rim/accent channels + an `rdRegime` command string + `rdRestart <count> <radius>`; `rdRestart` radius < 1 is a fraction of the smaller grid dimension.
- Color cycling is button-owned: world scripts have their former `colorCycle` defaults commented out (2026-07-09); reset paths send `colorCycle 0`.
- Abyss-stretched palettes (`tools/make-palettes.py`): `Abyss`, `Bioluminescence`, `TwilightZone` use `ABYSS_ANCHORS` — the underwater gradient spans ~2/3 of the ramp (−10..+1 cm), land compresses into the top third (+1..+15). Standard anchors: −10..+15.
- Whale cap: `AbyssGame::spawnWhale()` allows at most 2 whales (over cap it wakes a respawning whale instead); `maxCreatures` is 7.

### Arcade buttons and keyboard

`bin/arcade-buttons.py` maps `/dev/input/js0` (DragonRise) to pipe commands/world scripts; `--keyboard` mode reads terminal keys; `--selftest` runs hardware-free.

```text
buttons: 0 next_world · 1 toy_cycle · 2 add_water · 3 drain_water · 4 ecosystem_cycle
         5 wave_burst · 6 color_cycle_toggle · 7 reset · 8 crust_disturb · 9 physarum_preset · 10 add_water_gentle
keys:    1-7 mirror buttons 0-6 · w wave · t toy · c colorCycle · r reset · g gentle water · d crust · p preset · q quits
```

- Water actions are spring-loaded faucets: press opens (`addWater +/-step`), release cancels with the opposite sign; `drain_step` (default 2.0) vs `water_step` (0.5); `add_water_gentle` uses `addWaterGentle`. On encoder reconnect any held faucet is auto-canceled so water can't latch after a USB drop.
- `toy_cycle` walks off -> `toy_list` (all 11 toys, JSON) -> off, applying `toy_opacity` (JSON 0.85) on first enable.
- `ecosystem_cycle` walks `ecosystem_presets`: off -> predation(1.5/0.06/0) -> aggressive(3.0/0.12/0) -> mutualism(1.0/0/0.01).
- Joystick steering: outside `deadzone` 0.22 sends `whaleControl <dx> <dy>` every 0.12 s (`invert_x true` on this rig); centered = autonomous whale.
- Daemon self-heals: 2 s device retry, 1 s post-connect settle window, non-blocking FIFO writes (never fatal).

### Ping liveness command

```text
ping [token]   ->   pong [token]     # response on stderr; token echoed unchanged
```

A wedged main loop stops answering while the process still exists — usable for scripted liveness checks.

## 6. Reaction-diffusion features

### (a) Height-coupled Gray-Scott overlay (`~/src/arsandbox-rd` → ported to 5.1) — built, tuned, committed

A single-species Gray-Scott reaction-diffusion overlay whose feed/kill regime follows terrain elevation — the abandoned 2.8-era concept (§9c) rebuilt properly. Developed 2026-07-04 in the `~/src/arsandbox-rd` worktree (branch `feat/reaction-diffusion`, 6 commits `1d93028`→`be2886d`, **local-only**), tuned + hardened + palette-fixed by an adversarially-verified review run (ledger: this repo's `.ultra/rd-full-pass/PROGRESS.md`), then ported into the festival build with festival-specific changes (§4m).

- **Core:** `ReactionField.{h,cpp}` — a `GLObject` sibling of WaterTable2. RGBA32F `GL_TEXTURE_RECTANGLE_ARB` ping-pong pair on one FBO (R=U substrate, rest 1; G=V activator, rest 0; NEAREST/CLAMP_TO_EDGE). `numStepsPerFrame` (default 10) full-screen-quad substeps run in `display()` right after the water substep loop, each 4-tapping WaterTable2's bathymetry **read-only** — RD never writes water. Constructed only when `waterSpeed>0` (it borrows the water grid), so it fails safe/silent when water is off. No-auto-water compliant: the rd tree also parks fistbump (`fistBumpEnabled false`) and zeroes `waveWaterStrength`.
- **Height coupling:** the update shader normalizes elevation to t over `[rdElevMin,rdElevMax]` and piecewise-linearly blends three F/k anchors (`ReactionField.cpp:79-84`; finalized in `9140ad9` after 7 visual-tuning iterations): low **F=.0367/k=.0649** "mitosis" spots · mid **F=.0660/k=.0612** dense labyrinth · high **F=.0545/k=.0615** fat worms. **The naive Pearson labels invert in this height-coupled sim** — the labyrinth zone sits at *higher* F than the worm zone; don't map textbook Pearson parameter space onto low/mid/high naively. rd-tree defaults `rdElevMin/Max 8/24 cm` deliberately bracket the reworked three-hill synth scene (peaks 8/16/24 cm on a −4 cm floor, `tools/synth-kinect.cpp`); the 5.1 port retuned to 0/25 with U-shaped kill anchors (`1fa273a`).
- **Overlay (rd tree, `be2886d`):** `SurfaceAddReaction.fs` — palette-robust two-tone via `mix()` (deliberately not additive, so it can't blow out on bright palettes): slate fill `(0.16,0.22,0.26)`·0.90 + cool-white rim `(0.86,0.94,1.0)`·0.95; screenshot-verified across all nine colormaps (fixed a NebulaRealm hard-fail). Composites after water color; `setNumUniforms` 27→**28** in that tree. The 5.1 port instead uses the IQ-cosine living-tissue palette (§4m).
- **Hardening (`1a91887`):** GL_NEAREST re-asserted at each update pass (the display path binds LINEAR and filter state persists on the texture object), FBO-completeness check + throw, `rdSeed` clamps + warns on out-of-grid coords, `rdRange` rejects hi ≤ lo, cfg/code defaults aligned, `waveWaterStrength 0.1→0.0`. **The 5.1 port predates this commit and lacks the FBO throw, the NEAREST re-assert, and the `rdSeed` clamp+warn** (§12).
- **Interface (rd tree):** pipe `rd on|off` / `rdSeed [x y [r]]` / `rdClear` / `rdRange <lo> <hi>` / `rdSpeed <1-64>`; cfg `rdEnabled rdStepsPerFrame rdElevMin rdElevMax`. `ReactionField::setRegimes()`/`setTimeScale()` exist but nothing calls them — F/k anchors and dt are compile-time; runtime regime tuning needs new cfg/pipe wiring. Seeding key: **3** in the rd tree (event-tool slot 3, a deliberate piggyback on the shared per-user Vrui config — §7 gotcha); **z** in 5.1, where key 3 remains Previous World.
- **rd-tree extras/divergences:** no auto-seed (fully manual seeding); `tools/desktop-rd.sh` looping desktop launcher; `run-synth.sh` gained a FIFO keepalive but **still clobbers `etc/BoxLayout.txt`** (the `-slf` fix was never ported back) and has no `SYNTH_SCENE` switch; `worlds.list` + cyclers repointed at the rd tree.

### (b) Living Reef (paused, separate clone — `~/src/arsandbox-upstream/arsandbox`)

Two competing coral-like organisms (two-species Gray-Scott reaction-diffusion on a GPU RGBA32F grid: R=U1,G=V1,B=U2,A=V2) seeded from opposite sandbox edges, gated/shaped by terrain elevation and water depth, filling the basin over time, drawn as a reef overlay (warm-coral species A / cool-teal species B, IQ cosine palettes). Clones the WaterTable2 GLObject idiom; reads bathymetry/quantity textures **read-only**. Built against the 5.1 API (`Shader` ordered uniforms + `BufferedTexture` + `TextureTracker`). Full handoff: `~/src/arsandbox-upstream/LIVING_REEF_HANDOFF.md`; deep research + locked parameters in memory (`ar-sandbox-organic-growth-research`).

- **Files (uncommitted in that clone):** `GrowthTable.{h,cpp}` (core; incl. `debugDumpState` GPU read-back), `share/Shaders/GrowthUpdateShader.fs` (runtime-loaded reaction-diffusion step; 14 ordered uniforms), `GrowthShader.vs`, `SurfaceAddGrowthColor.fs`, plus `SurfaceRenderer`/`Sandbox`/`makefile` hooks and `SynthFrameSource.{h,cpp}` (`-synth` synthetic sensor — the precursor of the 5.1 stream tooling).
- **Status:** builds/links/runs on Vrui 14.1/Kinect 5.1; sim GPU-stable (no NaN) and evolves — verified via `debugDumpState` → `growth-{early,mid,late}.png`. **Two bugs:** species B never appears (hard `gateB = 1−gateA` zeroes B at its own seed in the low basin) and diffusion-dominated slow fill (smooth front, not a textured reef). **In-flight untested fix:** gate floors (`gate = 0.35 + 0.65*suit`) so terrain only biases dominance — shaders reload at runtime, so validation is one `growthdump.sh` run away (expect red from left AND blue from right).
- **Review fixes applied:** uniform cap 17→19 (hard throw when dipping-bed + reef both on), growth-state bind LINEAR→NEAREST (RGBA32F linear filtering unsafe on Mesa), smoothstep NaN-guard.
- **Locked sim params:** F=0.042 k=0.057 Du=0.18 Dv=0.09 dt=1.0, 6 substeps/frame, competition=0.30; stability bound Du·dt·4=0.72<1 (dt headroom to ~1.3; raise `numStepsPerFrame` to speed fill).
- **Harnesses** (`~/src/arsandbox-upstream/`): `growthdump.sh` (THE validation tool — 3-timepoint state dump; view-independent), `capture-readpixels.sh` (Vrui stdin `saveScreenshot` — path must be quoted), `navdbg.sh`. Run with `-uhm -synth`. The headless 3D view can't frame the sandbox (Vrui auto-detects the full :0 root as the screen) — validate via the state dump, not screenshots.
- **Remaining:** validate gate fix → tune fill/coral texture → revert debug instrumentation (SynthFrameSource prints, `receiveFilteredFrame` print, `[navdbg]` print, periodic `debugDumpState` call) → **port into `~/src/arsandbox-5.1` as a discrete coordinated merge** (insert `growthSampler` at the tail of the water block — which, since the RD port, means **after `reactionSampler`**; the ceiling is 31 with a widest registered path of 30, so growth takes the *last* free slot — bump `setNumUniforms` anyway for safety margin; not concurrently with other water-block edits) → control-pipe cmds (`growthEnable`/`growthReset`/`growthRate`) → optional education layer.

---

## 7. Engineering contracts & gotchas (hard-won; read before touching the live tree)

- **SurfaceRenderer ordered-uniform lockstep.** The custom `Shader` class matches the Nth `setUniformLocation` with the Nth `uploadUniform` after `use()`; a desync fails *silently*, over-registering throws. Current 5.1 water-block ceiling: **31** (base 27 → +crustSampler 28 → +creature uniforms 31); the RD port registered `reactionSampler` **last, after the creature uniforms**, without bumping the ceiling — widest registered path is now 30, one slot of headroom. The standalone rd worktree uses 28. Any new uniform must be inserted at the same relative position in both sequences, `setNumUniforms` bumped, and conditional uniforms guarded identically at register and upload. The Living Reef port adds `growthSampler` at the tail (after `reactionSampler`).
- **No-automatic-water product rule (hard).** The app must never add water by itself: `waveWaterStrength 0.0` in both the 5.1 and rd trees; fistbump waves, `waveBurst`, sonar pings, and halos are visual-only. Water enters only via the rain/dry keys, water tools, or explicit pipe commands. Unattended runs (demo loop) drain startup slosh; agents must not send water commands during unattended operation.
- **The per-user Vrui config is shared across ALL worktrees.** `~/.config/Vrui-14.1/Applications/SARndbox.cfg` matches by application name and binds keys to `VruiApplicationEventToolClass<N>`, where N is the raw `addEventTool` eventId in *whichever binary you launched*. Key 3 is "Previous World" in 5.1 but "Seed Reaction" in the rd tree (deliberate slot reuse); cfg section labels like `PrevWorldKey` can silently point at a different feature per binary. Changing `addEventTool` registration order rebinds keys with no warning, and the cfg lives outside every repo so it can't be diffed alongside code.
- **Linked worktrees + parallel sessions mutate git state mid-task.** `arsandbox-5.1`, `arsandbox-rd`, and `arsandbox-classic` share one object store, and the 5.1 tree's HEAD/status changed *during* the 2026-07-05 audit (Deep Hunt commits landed). Recheck git state at task boundaries; never cache it across waves.
- **`git add -A` hazard in 5.1:** the synth-abyss stream cache (`tools/synth-abyss.depth`, ~876 MB) is untracked and **not** covered by `.gitignore`.
- **Shockwave pool is a shared budget.** `kMaxShockwaves = 8` uniform slots: bump waves > hand halos > any future ring users (crust rings, etc.).
- **Legacy GLSL 1.10/1.20 only, Mesa-strict.** No `#version`; `gl_FragColor`; `texture2DRect`/`sampler2DRect`/`GL_TEXTURE_RECTANGLE_ARB` (integer texel coords); **never assign to a uniform** (the stock `snowMelt` bug); NEAREST not LINEAR on RGBA32F; `smoothstep(e,e,x)` = NaN; float render targets are unclamped (storing cm elevations in a channel is fine). Fragment-shader FBO ping-pong, not compute (Vrui compatibility context).
- **Shader hot-reload does NOT fire on write-via-rename** (inotify watches the old inode) — editor/Edit-tool writes need an app restart; in-place `>>`-style edits reload live. A broken edit keeps the stale compiled shader running.
- **`sf` scaling:** geometric cm parameters must be multiplied by `sf = scale/100` at ingestion (config load does this); time and dimensionless params are not scaled.
- **`:0` is a shared singleton.** One SARndbox at a time; **never blanket-`pkill SARndbox`** (it has killed a parallel session's run) — kill by tracked PID.
- **Parallel-session discipline:** read handoff memories at session start; changes you didn't write in a shared tree are probably another session's work — confirm intent via git history + handoff notes before deleting (this mistake actually happened to Hand Halos; they had to be restored).
- **Vrui CommandDispatcher reads stdin/the FIFO:** hold a writer open on `bin/pipe.fifo` (the synth harness's pipe-keepalive) or the dispatcher sees EOF. The stdin channel also accepts `saveScreenshot "/abs/path.png"` (quoted — the unquoted coder only accepts `[A-Za-z0-9_]`).
- **Paths/build:** space-free build path only (`~/src/...`); `bin/` is gitignored in arsandbox-5.1 (force-add scripts); `/tmp` is noexec (executable helpers belong under `$HOME`); sudo faillock `deny=5`/15-min — batch sudo, stop after 3, never retry an auth failure.
- **Pipe transport limit:** one ≤1023-byte read per frame — pace script writes.

---

## 8. Platform & toolchain

**Vrui VR Toolkit** — GPL C++ SDK: Misc/Math/Geometry/Threads/Plugins foundations, IO (FileMonitor), Comm, GL (`GLObject`/`GLContextData` per-context GPU state, extension wrappers), GLMotif GUI, SceneGraph, Vrui core (Application, runtime-loadable tools, InputDevice, per-app config + event tools, CommandDispatcher). **Kinect package** — drives Kinect v1/v2 + RealSense; `FrameSource`/`FrameBuffer`, `Projector2`, depth/color codecs (distinct from the SARndbox grid codec), per-serial `.dat` calibration.

| Component | Requires | On this machine |
|---|---|---|
| **`~/src/arsandbox-5.1`** (live) | Vrui ≥14.0, Kinect ≥5.0 | **Vrui-14.1 + Kinect-5.1 installed to /usr/local** — native match. Kinect v2 serial V2-070654640947 works. |
| `~/src/arsandbox-rd` (RD standalone) | same | Linked worktree of the same repo; builds against the same /usr/local install. |
| `~/src/arsandbox-upstream/` (Living Reef) | same | Self-contained dev-install inside the tree (`Vrui-install/share/Vrui-dev/make`); also builds against /usr/local. |
| ARSandbox-with-worlds (archive) | makefile defaults Vrui-13.1 | Compiles clean against 14.1 via `make VRUI_MAKEDIR=/usr/local/share/Vrui-14.1/make` — but only from a space-free copy. |
| fistbump-sarndbox2.8 (archive) | SARndbox-2.8 + Vrui-8.0 + Kinect-3.10 | **Not installed** (bases in git history); the live version is the 5.1 port. Pure-logic tests run anywhere: `tests/run_tests.sh`. |

GPU reality: Mesa iGPU renders everything; the RTX 3050 is unreachable for GLX offload under Xwayland (§4h).

---

## 9. The archived work (this repo, `ARSandbox-authored/`)

### (a) ARSandbox-with-worlds/ — the main authored fork (~5.0 era)

- **Control-pipe extensions.** The transport (`-cp`, non-blocking FIFO read, `tokenizeLine`/`isToken`, base upstream commands) is upstream; authored work = new command branches in the `frame()` dispatcher (~`Sandbox.cpp:1432–1875`) + supporting setters, and the default `controlPipeName` changed to `"pipe.fifo"`. Parsing is single-threaded on the GL thread (no renderer races).
- **World-switching.** Entirely shell-driven (C++ has no "world" concept): `bin/next-world.sh`/`previous-world.sh` cycle `etc/worlds.list` → world scripts echo pipe commands. Five worlds (neon + the four presets added 2026-06-30: arctic-crystal, alien-toxic, volcanic-inferno, inverted-neon; self-locating, paced writes). **Cycling is still broken out of the box** — hardcoded `/home/dad/src/arsandbox-main` in both cycler scripts and every `worlds.list` entry (§11 High).
- **Texture-warping** (implemented + runtime-verified 2026-06-30, completed in `dd96e9f`): `loadWarpTexture`/`useWarpTexture`/`warpIntensity`/`textureScale`/`gradientThreshold`/`warpMode`/`textureBlendMode`/`textureOpacity`; lazy image load during rendering with a 1×1 white fallback; warp texture in the per-context `DataItem`; `setNumUniforms` 25→32 with uploads reordered to match registration; shader `share/Shaders/SurfaceContourWarp.fs` (Low-severity rough edges remain — §11).
- **Color-cycling** (`ElevationColorMap` 208–275): rotates the 256-entry palette; weaknesses: full 1D-texture re-upload every frame + a load-failure path that silently disables cycling. (The live 5.1 build replaced this approach with the luma-preserving hue rotation.)
- **Water-param plumbing** over unmodified upstream setters (`rainStrength`, `evaporationRate`, `waterAbsorption`, `waterMode`, `waterRoughness`, `snowLine`, `snowMelt`, `waterColor`, `waterReflectionColor` + GUI sliders); the GPU solver untouched; input-validation gaps (§11).
- **RemoteServer / SandboxClient + Huffman codec** (TCP port 26000): server quantizes bathymetry/water/snow grids to 16-bit, one intra-frame on connect then inter-frame deltas; `BitSource/BitSink` → static-tree Huffman → Paeth-predicting intra/inter compressors (zero-run cap 512). Verbatim Kreylos sources — **and therefore also present in the running 5.1 tree**. Server robust; the client has a known memory-safety issue (§11; details withheld until reported upstream).

### (b) fistbump-sarndbox2.8/ — the fistbump feature as authored (overlay on pristine 2.8)

Pure-logic detection pipeline (no Vrui/GL deps, assert-based unit tests clean under `-Wall -Wextra -Werror` + ASan/UBSan): `FistBumpTypes.h` (base-plane cm types), `HandTracker` (id assignment, smoothed velocity + fist confidence, per-track dt), `FistBumpDetector` (two closing fist-confident hands → `BumpEvent`; blob-merge handling; dedupe + spatial/temporal cooldown), `Shockwave`/`ShockwaveManager` (expanding-ring pool, `maxRadius`, lifetime fade). Thin integration: `HandExtractor` exposes `fingerCount`; `SurfaceRenderer` gains the shockwave uniform array (zero-wave path bit-identical); `Sandbox` runs the pipeline in `frame()` and registers a water-pulse `AddWaterFunction`. Verified as the exact diff vs 2.8; never compiled here (needs Vrui-8.0) — the live version is the reviewed, hardened 5.1 port (§4a). Design spec: `docs/superpowers/specs/2026-06-30-fistbump-energy-wave-design.md`.

### (c) Gray-Scott experiment (abandoned 2.8-era files, reference only — concept since rebuilt)

Three files (edits in `DepthImageRenderer.cpp` + 2 shaders) attempting a single-pass reaction-diffusion overlay. **Does not compile** (empty-argument uniform calls) and the design is broken end-to-end (no ping-pong, A/B from one LUMINANCE channel, uniforms never set, array overflow vs the 2.8 header). The concept has since been done right **twice**: the Living Reef's two-species GrowthTable (§6b) and, as of 2026-07-04, the working single-species height-coupled `ReactionField` (§6a) — do not conflate these archive files with either. **Omit these files when rebuilding fistbump.**

---

## 10. Consolidated findings (code review of the archived work; updated 2026-07-02)

Paths relative to `ARSandbox-authored/ARSandbox-with-worlds/` unless prefixed. Findings resolved by `dd96e9f` (texture-warp), `ebccc54` (world presets), and `b7b66a8` (hygiene) removed or marked. **The control-pipe and codec findings also describe code running in `~/src/arsandbox-5.1`** (same upstream lineage) — fixes for the live system belong there. A 2026-07-05 `docs/workspace-fix-guide.md` (untracked, with a 645-line critique beside it) expands these findings into repair work-packages for this archive; its own critique judges it a useful triage memo but **not a self-contained repair dossier** — verify file/line references before executing from it.

### Critical

| Sev | Component | File:line | Issue | Recommendation |
|---|---|---|---|---|
| Critical | network client | `SandboxClient.cpp` | Known memory-safety issue in the remote streaming client (upstream code); details withheld until reported upstream. Do not connect the client to untrusted servers. |
| Critical | Gray-Scott | `fistbump-sarndbox2.8/DepthImageRenderer.cpp:410-413` | Does not compile (empty-argument uniform calls); whole TU fails. | Reference only; omit when rebuilding fistbump (full revival notes in §9c / Low table). |

### High

| Sev | Component | File:line | Issue | Recommendation |
|---|---|---|---|---|
| High | build/portability | `bin/next-world.sh:4`, `previous-world.sh:4`, `etc/worlds.list:1-5` | Hardcoded `/home/dad/src/arsandbox-main` in the cyclers + every list entry → world cycling broken on any other checkout. (The live 5.1 tree has its own fixed, catalog-driven cyclers.) | Derive from `${BASH_SOURCE[0]}`; store bare basenames resolved against `bin/`. |

### Medium

| Sev | Component | File:line | Issue | Recommendation |
|---|---|---|---|---|
| Medium | core (also in 5.1) | `Sandbox.cpp:1416-1424` | Control-pipe read loses commands at the 1023-byte boundary and drops trailing partial lines (no cross-frame accumulator). World scripts pace writes to compensate. | `std::string` accumulator; split complete lines only; loop `read()` until `EAGAIN`. |
| Medium | core (also in 5.1) | `Sandbox.cpp:1544,1579-1581,1716-1718,1737-1739,1800,1813,1826,1865` | No NaN/Inf/range validation on parsed floats (`atof`) — `dippingBed 0 0 0 0` → `normalize()` div-by-zero; `"nan"`/`"inf"` reach GL uniforms. | `std::isfinite`, clamp colors/opacity to [0,1], reject zero-length normals, log rejects. |
| Medium | core/build | `bin/neon.sh` vs `bin/arctic-crystal-world.sh` vs `bin/texture-warp-test.sh`; C++ default | Three pipe-path conventions (relative `pipe.fifo`, script-dir `bin/pipe.fifo`, `/tmp/SARndbox.pipe`) — some example scripts never reach the app. The 5.1 build standardized on `bin/pipe.fifo`. | Standardize one absolute path everywhere. |
| Medium | surface | `ElevationColorMap.cpp:247-275` | Cycling re-uploads all 256 entries every frame even when unchanged. (Superseded in 5.1 by the hue-rotation implementation.) | Cache last shift; or shader-side offset. |
| Medium | network | `BitSource.h:56-121` | DoS: blocking `IO::File` reads with no timeout wedge startup/dispatcher threads; decode errors swallowed without disconnect. | TCP read timeout = fatal; bound bytes/time; tear down on exception. |
| Medium | tools/DEM | `PropertyGridCreator.cpp:390-433` | `new GLfloat[...]` leaked per property-grid save / on exception (upstream). | RAII. |
| Medium | build | `Config.h.template:25-26` + committed `Config.h` | `/home/dad` baked into template and committed generated header. | Neutral placeholders; gitignore generated `Config.h`. |
| Medium | build | `makefile:27` | Default `VRUI_MAKEDIR=/usr/local/share/Vrui-13.1/make` doesn't exist here; bare `make` fails. | Default to 14.1 / auto-detect, overridable. |

### Low / Info (grouped; representative)

| Sev | Component | File:line | Issue |
|---|---|---|---|
| Low | core | `Sandbox.cpp:1312` | Unconditional `close(controlPipeFd)` on possibly −1 fd. |
| Low | core | `Sandbox.cpp:1633-1643` | `colorMap` can throw mid-loop over windows → mismatched maps. |
| Low | core | `Sandbox.cpp:1497,1505` | `waterMode` derefs `waterModeRadioBox` without the usual null guard. |
| Low | core/surface | `Sandbox.cpp:1839,1852` | `warpMode`/`textureBlendMode` accept arbitrary ints; blend 0 ignores opacity. |
| Low | water | `LocalWaterTool.cpp:183`; `Sandbox.cpp:333,339` | Unguarded division by `waterSpeed` (slider notch at 0) → NaN rain (`GlobalWaterTool.cpp:76` has the right guard). |
| Low | water | `Sandbox.cpp:1470,1518-1520` | Pipe params bypass slider clamps; `waterAttenuation>1` → `pow(negative,frac)` NaN. |
| Low | surface | `ElevationColorMap.cpp:70-78` | Load failure leaves cycling permanently disabled. |
| Low | DEM | `DEM.cpp:114-122` | On-disk dims trusted before alloc (local input, upstream). |
| Low | DEM | `BathymetrySaverTool.cpp:270-271` | Leftover `// DEBUGGING` cout on every save (upstream). |
| Low | shaders | `SurfaceContourWarp.fs:87-96,145-147` | Warp rough edges: `flowWarp` time hardcoded 0.0; radial center in pixel coords; gradient/threshold unit mismatch; samples depth at `gl_FragCoord.xy`. |
| Low | build | `arsandbox.desktop:7` | `Exec` uses `~/src/arsandbox-main`; assumes PATH. |
| Low | Gray-Scott | `GrayScottShader.fs` | If ever revived: two RG32F ping-pong targets, integer texel offsets, `dt≈0.2-0.5`, f=0.055/k=0.062 (current: single-pass, one LUMINANCE channel, unset uniforms, 4× stability violation). |
| Info | water/shaders | `WaterTable2.cpp`, `Water2*.fs` | **Negative result:** no authored defects in the GPU solver/FBO lifecycle/CFL handling in the archive — all upstream. (The live tree then *added* authored solver-adjacent code: amortization + the snowMelt fix — reviewed.) |
| Info | network/build | repo scan | Protocol plaintext/unauthenticated (any server/MITM is a full trust source). No external secrets in tracked files — only `/home/dad` path leakage. |
| Info | hygiene | git history | Working tree cleaned in `b7b66a8` (9.3M qdrant cache, 3.1M debug ELF removed) but **git history still carries them + ~60M vendored trees + `/home/dad` paths** — `git filter-repo` decision still open before wide sharing. |

---

## 11. Cross-cutting themes & risks

- **Untrusted-input handling is the top security risk.** `SandboxClient` (archive *and* live tree, if streaming is used) has a known memory-safety issue (details withheld until reported upstream); the protocol is plaintext and unauthenticated. The control-pipe parser and DEM loader share the raw-`atof`/unvalidated-dimension pattern.
- **The ordered-uniform lockstep is the top correctness fragility** — now carrying five authored feature blocks (waves/halos, wake, crust, creatures, reaction overlay; ceiling 31, widest registered path 30) with growth queued as a sixth. Every addition must recount both sequences for every feature-flag combination. It has already bitten twice (warp overflow/misorder in the archive; the Living Reef dipping-bed throw).
- **Hardware validation debt.** Everything shipped through 2026-07-05 is synth-validated only. The projector look (palettes, lava, creature contrast, the RD overlay through real sand colors), fistbump segmentation (`handMaxFgDepth`), the Deep Hunt hunt cycle in motion, and arcade wiring are all pending physical setup. Calibration itself (getCalib → BoxLayout → CalibrateProjector) has never been done on this rig.
- **Unpushed work (2026-07-05):** this repo and 5.1-through-`e257ae6` are now pushed. The concentrated risk is the **local-only `feat/reaction-diffusion` branch** (6 commits, not on `fork` at all) plus the newest 5.1 commits (RD port + Deep Hunt + follow-ons; 7 and climbing). Push remains user-gated; nudge for the word.
- **Feature divergence across worktrees is a new failure mode:** the RD overlay exists in two diverged copies (hardened rd-tree original vs auto-seeding 5.1 port that is missing two hardening fixes), the synth harness differs per tree (`-slf` no-clobber and `SYNTH_SCENE` only in 5.1; FIFO `<>` keepalive fix uncommitted), and the shared per-user Vrui config binds the same key to different features per binary (§7).
- **Parallel-session coordination** is now a recurring operating mode (three sessions shared these trees on 2026-07-02). The contracts in §7 (handoff memories, `:0` singleton, no blanket pkill, targeted edits on shared memory files) are what kept it safe — one real casualty (Hand Halos stripped, then restored) established the lesson.
- **Portability of the archive:** `/home/dad` in the cyclers/`worlds.list`/`Config.h*`; nothing builds from this repo's own path. The live tree has none of these problems.
- **Two build-worthiness tiers, unchanged:** fixes for the running sandbox belong in `~/src/arsandbox-5.1`; `ARSandbox-authored/` is archive/reference. Provenance trap per §2.

---

## 12. Open questions & pending work (prioritized)

1. **Deep Hunt remaining phases** (possible festival deadline **2026-07-09** — hearsay, via `2192398`'s commit message): `ReactionField::wipe(cx,cy,r)` shockwave coupling (whale catch / `waveBurst` locally erase the RD pattern, which regrows via auto-seed), cfg/pipe knobs for the squid parameters (`squidDepthThreshold`, `cellsPerSquid`, `huntEscapeChance`…), then synth validation of the full hunt cycle.
2. **RD hardening parity:** port `1a91887`'s FBO-completeness throw, update-pass GL_NEAREST re-assert, and `rdSeed` coordinate clamp+warn from `~/src/arsandbox-rd` into 5.1; fix the stale Du/Dv header comment in `ReactionUpdateShader.fs`; decide whether the rd tree's palette-robust slate/white overlay or 5.1's IQ-cosine palette is canonical.
3. **Physical bring-up** (user + hardware): `sudo KinectUtil getCalib 0` (faillock rules — batch, stop after 3), aim the Kinect + fill `etc/BoxLayout.txt` in RawKinectViewer, `./bin/CalibrateProjector -s W H`, then run with `-fpv`. Tune on sand: fistbump (`handMaxFgDepth`, `fistMinConfidence`), palettes/water colors, crust band/time/color, abyss creature size/gate, the RD overlay band/palette, the molten-lava look, and the fight orbit motion.
4. **Pushes (user-gated):** this repo and 5.1-through-`e257ae6` are pushed; outstanding are 6 commits on 5.1 (RD port + Deep Hunt) and the **entire local-only `feat/reaction-diffusion` branch**. Say the word.
5. **Synth-harness hygiene (5.1 + rd):** gitignore the stream caches (`tools/synth-*.{depth,color}` — the abyss `.depth` is ~876 MB and one `git add -A` from being staged); commit or drop the uncommitted `run-synth.sh` read-write-keepalive fix; port the `-slf` no-clobber fix back to the rd tree's `run-synth.sh`.
6. **Arcade buttons:** plug in the DragonRise encoder, `python3 bin/capture-buttons.py`, press each button, write the numbers into `bin/arcade-map.json`, verify the daemon's mapping.
7. **Living Reef:** validate the gate-floor fix (`growthdump.sh`), tune fill/texture, revert instrumentation, then port into 5.1 as a discrete merge (growthSampler at the water-block tail, after `reactionSampler`; bump `setNumUniforms`), add pipe commands.
8. **SandboxClient memory-safety issue:** report it upstream; decide whether the 5.1 build will ever use remote streaming — if yes, fix it *there* first. Also settle the trust model (LAN-only vs internet-reachable).
9. **Control-pipe hardening (5.1):** cross-frame accumulator, `std::isfinite`/range clamps, the `waterSpeed==0` division guards.
10. **Fate of `docs/workspace-fix-guide.md` + critique** (both untracked here): commit as-is, rework per the critique's findings, or fold the durable parts into §10 and drop the rest.
11. **User's 4th animated-interaction pick is still open** — the user chose "something else" from the 12-idea menu without saying which. CrustField already realizes Dwell Bloom / Dig Sparkles, so it may be moot; remaining menu: Heartbeat Palette, Aurora Terrain, Rain Sorcerer, Fist Slam Geyser, Swipe-to-Surge, Firefly Flow-Particles, Pond Spirits (specs in memory `ar-sandbox-shader-ideas-and-perf`).
12. **Git-history rewrite decision** for this repo (qdrant index embedding source snippets, debug binary, `/home/dad`, ~60M vendored trees — all in history only): `git filter-repo` vs forward-only, before any wide sharing. **No rewrite without explicit user OK.**
13. **Fate of the with-worlds archive:** ever built again (then de-`/home/dad` + retarget `VRUI_MAKEDIR`) or purely reference (then the kit README warning suffices)?
14. **Education layer** for Living Reef / Into the Deep (legend + one-line state captions + lesson presets) — deferred until the visuals are tuned on hardware.

---

## Key paths

**This repo:** `ARSandbox-authored/README.md` (rebuild kit); `ARSandbox-authored/ARSandbox-with-worlds/{Sandbox.cpp, SurfaceRenderer.cpp, ElevationColorMap.cpp, SandboxClient.cpp, RemoteServer.cpp, Intra/InterFrame*.{cpp,h}, BitSource.h, Config.h.template, makefile, bin/*.sh, etc/worlds.list, etc/*.cpt, share/Shaders/SurfaceContourWarp.fs}`; `ARSandbox-authored/fistbump-sarndbox2.8/{FistBumpTypes.h, HandTracker.*, FistBumpDetector.*, Shockwave.*, Sandbox.*, SurfaceRenderer.*, tests/}`; `docs/superpowers/specs/2026-06-30-fistbump-energy-wave-design.md`; `docs/workspace-fix-guide{,-critique}.md` (untracked); `.ultra/rd-full-pass/PROGRESS.md` (the RD tuning-run ledger).

**Live build (`~/src/arsandbox-5.1`):** `docs/INTO-THE-DEEP-HANDOFF.md` (the operational handoff); `docs/superpowers/specs/{2026-07-02-into-the-deep-design.md, 2026-07-05-deep-hunt-ecosystem-design.md}`; `Sandbox.cpp` (pipe dispatch + cfg), `SurfaceRenderer.cpp` (uniform lockstep), `CrustField.*`, `NavField.*`, `AbyssGame.*` (Deep Hunt), `ReactionField.*`, `SandSculptTool.*`, `WaterTable2.*` (amortization); `share/Shaders/{SurfaceAddWaterColor,SurfaceAddCrust,SurfaceAddAbyss,SurfaceAddReaction,ReactionUpdateShader,Water2WaterUpdateShader}.fs`; `tools/{run-synth.sh, synth-kinect.cpp, verify-synth.cpp, make-palettes.py, desktop-synth-demo.sh}`; `bin/{curate-worlds.sh, next-world.sh, arcade-buttons.py, capture-buttons.py, arcade-map.json, README-arcade.md, README-worlds.md}`; `etc/{SARndbox.cfg, vrui-app-SARndbox.cfg, worlds.catalog, playlists/, *.cpt}`.

**RD standalone (`~/src/arsandbox-rd`):** `ReactionField.{h,cpp}`; `share/Shaders/{ReactionFieldShader.vs, ReactionUpdateShader.fs, SurfaceAddReaction.fs}`; `tools/desktop-rd.sh`; `etc/SARndbox.cfg` (rd block); the shared per-user key bindings live in `~/.config/Vrui-14.1/Applications/SARndbox.cfg` (outside every repo — §7).

**Living Reef (`~/src/arsandbox-upstream/`):** `LIVING_REEF_HANDOFF.md`; `arsandbox/{GrowthTable.*, SynthFrameSource.*, share/Shaders/{GrowthShader.vs, GrowthUpdateShader.fs, SurfaceAddGrowthColor.fs}}`; `growthdump.sh`, `capture-readpixels.sh`, `navdbg.sh`.
