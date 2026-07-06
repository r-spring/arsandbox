# Physarum Living Network — Terrain-Reactive Trail System

**Date:** 2026-07-06
**Status:** Approved (brainstorm), ready for implementation planning
**Build:** `~/src/arsandbox-5.1`, branch `feat/fistbump-energy-wave`

## Goal

An ambient, always-on slime-mold (*Physarum*) trail network that grows across
the sandbox toward terrain-derived "food" — basins the crowd digs, amplified
by water — while being physically unable to enter deep water or climb the
highest peaks. No goal, timer, or score: the payoff is watching a living
network continuously re-solve itself as people reshape the sand, exactly like
the RD overlay and Deep Hunt, but visually distinct (a duotone branching
network instead of a diffuse texture or discrete creatures).

## Background — what already exists (evolve, don't rebuild)

Two existing systems are the direct precedent for how this is built:

- **`AbyssGame` (CPU-simulated, GPU-rendered)** already proves the split this
  feature needs: creature state lives in CPU structs (`Creature` array,
  `NavField` Dijkstra gradients), and only the *result* is pushed to the GPU
  each frame for SDF rendering in `SurfaceAddAbyss.fs`. Physarum follows the
  same split, just at a much larger scale (tens of thousands of agents instead
  of six creatures), so instead of uploading per-agent uniforms it uploads one
  **texture** — closer to how `ReactionField` exposes a sampler.
- **`SandSculptTool` / `Sandbox::frame()`** already prove that a CPU-side
  filtered depth buffer exists *before* it's uploaded to the GPU as bathymetry
  (that's how sand sculpting injects its offset layer). Physarum reads
  **that same CPU buffer** for elevation — it never needs a GPU→CPU readback
  to know terrain height.
- The **shockwave ring-effect pool** (`kMaxShockwaves=8`, used by fistbump
  waves and hand halos) is a reusable "small ring pulse" system — the
  shoreline-bloom juice (below) reuses it rather than inventing new plumbing.
- The **ordered-uniform lockstep** in `SurfaceRenderer` currently sits at a
  ceiling of 31 with 30 registered on the widest path (RD's `reactionSampler`
  took the second-to-last slot). Physarum's `physarumSampler` takes the last
  free slot; anything added after this needs the ceiling bumped.
- **No-automatic-water product rule** stands: Physarum only *reads*
  bathymetry and water depth, it never calls `addWater`.

## Locked requirements (user)

1. **Nodes come from the terrain, not props.** A basin the crowd digs becomes
   a node automatically; water sitting in it makes the node stronger; a hand
   press can also drop a node (deferred to a fast-follow — see Out of scope).
2. **Purely ambient.** No goal, timer, fail state, or score — a living network
   plus reactive juice (blooms, pulses, idle breathing).
3. **One colony, duotone by network age**, not two competing colonies. High
   contrast, easy to read at a glance: bright chartreuse for actively growing
   tips, deep violet-indigo for settled backbone.
4. **Hard elevation/water gating.** The network cannot enter cells at or below
   `physarumElevMin` (default **-1 cm** — "permanent water territory") or
   above `physarumElevMax` (near the peaks). Water still *attracts* the
   network (a flooded basin is a strong food source) but the network is
   physically stopped at the boundary — it rings the shoreline instead of
   entering, and hugs the base of peaks the same way.
5. **No automatic water** — reaffirmed; Physarum is read-only against the
   water simulation.

## Approved behavioral conditions

- **N1 — Basin detection:** a dug depression below a depth threshold becomes a
  node automatically; strength scales with basin depth.
- **N2 — Water amplifies:** water sitting in a node's basin increases its
  strength (brighter/thicker branch), independent of the elevation gate below.
- **N3 — Filling removes it:** filling a basin back in fades the node and lets
  its branch atrophy (trail decay does the rest — no special-case needed).
- **G1 — Attraction crosses the wall, agents don't:** the node's pull is a
  diffusing scalar, so it's felt right up to the elevation/water boundary;
  only the *agent's own movement* is clamped, producing the shoreline-hugging
  look with no extra logic.
- **G2 — Same rule at the high end:** `physarumElevMax` blocks climbing near
  peaks the same way `physarumElevMin` blocks entering deep water — no special
  attraction at the top, just a hard ceiling.
- **C1 — Duotone by age, not by colony:** color encodes how long a cell has
  been part of the network (chartreuse → violet), not two separate
  populations. A branch visibly "cools" once it stops actively extending.
- **E1 — Ambient forever:** the feature runs unattended in the festival demo
  loop with no win/lose state, matching RD and Deep Hunt.

## Technical design

### Architecture — CPU-owned simulation, GPU-uploaded texture

`PhysarumField` is a new `GLObject`, constructed alongside `crustField` /
`reactionField` under `waterSpeed>0` (it needs the water grid to exist, and
reads water depth from it — see below).

Unlike `ReactionField` (a pure GPU fragment ping-pong), **the entire
simulation — agents, trail deposition, diffusion, decay, and age tracking —
runs on the CPU** in plain arrays, then the finished trail field is pushed to
the GPU with a single `glTexSubImage2D` upload per frame for compositing. This
is a deliberate departure from the RD overlay's all-GPU design, for two
reasons specific to this codebase:

1. **Per-agent deposition ("scatter writes") has no clean fragment-shader
   expression** without compute shaders — this is exactly the limitation the
   pattern-overlay research identified for Physarum. Keeping agents on the CPU
   sidesteps it entirely; the CPU can `array[y][x] += 1` in a tight loop.
2. **It avoids the GPU→CPU readback stall** already known to hurt this
   codebase (the water sim's per-substep CFL `glReadPixels` calls, amortized
   in `ac30fbc`). Since the trail field lives in CPU memory, agents sense it
   directly — no readback is needed to close the sense→move→deposit loop.
   The *one* place this feature does need to see GPU-only data is water depth
   (below), and that path is deliberately throttled and downsampled to avoid
   repeating that mistake.

Texture upload (CPU → GPU, cheap, non-blocking) is one-directional, so this
never reintroduces a stall.

### Elevation input (no readback needed)

Physarum reads the **same CPU-side filtered-depth buffer** `SandSculptTool`
already reads before it's uploaded as bathymetry. No GPU round-trip.

### Water-depth input (throttled, downsampled readback)

Water depth is GPU-only (`WaterTable2`'s quantity texture), so this is the one
place a GPU→CPU transfer is unavoidable — used only for (a) node strength
amplification and (b) the wet/blocked test. To avoid the CFL-readback
mistake: render the quantity texture down to a small offscreen buffer (e.g.
80×60, ~4,800 px vs. 307,200 at full grid) and `glReadPixels` *that*, on a
throttled cadence (`physarumWaterReadbackInterval`, default every 4–8 frames
— water depth changes slowly relative to trail growth, so staleness is
imperceptible).

### Node detection & lifecycle

On a slow tick (0.5–1 s, not every frame): connected-component scan of the CPU
elevation buffer for cells below `nodeDepthThreshold`; each component's
centroid becomes a node, `strength = basinDepth × (1 + nodeWaterAmplify ×
waterDepthAtCentroid)`. Capped at `physarumMaxNodes` (default 16, mirroring the
shockwave pool's `kMaxShockwaves=8` precedent) — if more basins exist, keep the
strongest N. A node's strength naturally follows N1–N3 above with no extra
state: dig it → appears; add water → brightens; fill it → strength drops to
zero and the trail decay in the field removes the branch on its own.

### Agent steering & the walkable-band clamp

Standard three-sensor Physarum loop per agent, run on the CPU each frame:
sense (trail + node-attraction − slope-cost) at center/left/right probe
points, turn toward the strongest, advance one step, deposit.

Node attraction is computed directly from the small capped node list (≤16
entries) — cheap enough to sum per sensor per agent without any texture
lookup.

Before committing a step, test the candidate cell against the walkable band:
blocked if `elevation ≤ physarumElevMin`, `elevation ≥ physarumElevMax`, or
`waterDepth ≥ physarumWetDepthThreshold` (the last term is independent of
elevation, so a genuinely wet shallow cell blocks too). If blocked, the agent
holds position and deflects its heading along the boundary rather than
reversing — this is what produces the shoreline-hugging/peak-hugging look
(G1/G2) with no special-cased "avoid water" logic; it falls directly out of
the movement clamp plus attraction-through-diffusion.

### Trail field dynamics (two channels, CPU-owned)

- **R (density):** agents deposit on arrival; each tick, diffuse (small
  repeated box-blur kernel) and decay (multiply by <1) — unused branches fade,
  keeping the network continuously re-solving rather than accumulating
  forever.
- **G (age):** increments while a cell's R stays above a "settled" threshold;
  resets toward 0 as R decays back near zero. This is what drives the duotone
  — G near 0 reads as an active growing tip, G near 1 as settled backbone.

### Rendering (`SurfaceAddPhysarumColor.fs`)

New `physarumSampler` uniform + `addPhysarumColor()`, composited into the
shared single-pass shader (takes the last free uniform slot — see
Background). Color = a two-stop palette lookup by G (bright chartreuse →
deep violet-indigo), brightness/alpha modulated by R.

**Juice:**
- **Shoreline bloom:** when trail density at cells adjacent to a node's
  blocked boundary stabilizes above a threshold for a sustained duration,
  trigger a bloom pulse there — reusing the existing shockwave ring-effect
  pool rather than new machinery.
- **Idle breathing:** if no new node and no significant terrain change for a
  while, apply a slow global brightness sway across the whole network.

### Config / control pipe

cfg: `physarumEnabled`, `physarumAgents` (count), `physarumDecay`,
`physarumDiffuse`, `physarumSlopeCost`, `physarumElevMin` (-1 cm),
`physarumElevMax`, `physarumWetDepthThreshold`, `nodeDepthThreshold`,
`nodeWaterAmplify`, `physarumMaxNodes` (16), `physarumAgeGrowRate`,
`physarumAgeDecayRate`, `physarumWaterReadbackInterval`.

Pipe: `physarum on|off`, `physarumClear` (zero both channels),
`physarumSeed [x y]` (manual test node, for validation without digging).

### Performance budget

- Agent count: start around 60,000–120,000 (tunable); each does 3 sensor
  samples + 1 move + 1 deposit per frame — plain C++ array iteration, no GPU
  involvement in the simulation itself.
- Trail grid: start at the water grid's own resolution; coarsen to a
  dedicated lower-res grid only if profiling shows it's needed.
- The only GPU→CPU sync is the throttled, downsampled water-depth readback
  above — everything else is CPU-internal or a one-way CPU→GPU upload.

## Tuning defaults (start here, tune live on synth)

`physarumElevMin` -1 cm · `physarumElevMax` — set a few cm below the current
scene's peak band, retune per scene like RD's `rdElevMax` · `nodeDepthThreshold`
sized to catch a hand-dug pit, not natural terrain noise · `physarumMaxNodes`
16 · `physarumWaterReadbackInterval` 4–8 frames · agent count 60k–120k,
adjusted to hold frame budget alongside the water sim and other overlays.

## Build sequence

1. **`PhysarumField` skeleton** — GLObject, CPU agent array + trail buffer
   allocation, texture upload path; verify the pipeline with decay only (no
   steering yet).
2. **Node detection** — connected-component basin finder off the existing
   CPU elevation buffer, node list with dig/water-amplify strength, capped
   count.
3. **Agent steering + walkable-band clamp** — sensing, turning, movement,
   the elevation/water gate, deposit.
4. **Trail dynamics** — diffuse + decay (R), age evolution (G).
5. **Rendering** — shader + `SurfaceRenderer` uniform wiring, duotone
   palette.
6. **Juice** — shoreline bloom (reusing the shockwave pool), idle breathing.
7. **Config + pipe knobs**, then tune live and validate (below).

## Validation (no hardware)

Run the looping synth demo. Confirm: digging a pit spawns a node and a
branch grows to it; pouring water into the pit brightens/thickens the branch;
filling the pit fades it out via ordinary decay; the network never crosses
into the synth scene's deep-water zone or over its highest peak — it visibly
rings/hugs the boundary instead; growing tips read visibly different in color
from settled trail; the whole thing runs indefinitely with no score/timer
and shows idle breathing when left untouched.

## Out of scope / stretch

- **Hand-press nodes** — deferred; wire up once `HandExtractor` integration
  is worth the added complexity over terrain-only nodes.
- **Two-colony variant** — explicitly considered and set aside this round in
  favor of single-colony duotone; a legitimate future variant given the
  Living Reef precedent for multi-population competition, not a rejected
  idea.
- **Dedicated lower-res trail grid** — only if profiling shows the water-grid
  resolution is too costly for the target agent count.
- Any score/goal/timer logic — explicitly out per the ambient-only
  requirement.
