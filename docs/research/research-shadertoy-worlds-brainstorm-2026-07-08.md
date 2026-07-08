# Shadertoy techniques → sandbox worlds — brainstorm

Date: 2026-07-08. Status: idea pool for narrowing — nothing here is committed work.
Method: each URL was identified and digested (source mirrors located for 4/7; the
other 3 corroborated via multiple independent references), the repo's render
pipeline / worlds system / extension points were mapped and spot-verified against
source, then three ideation passes (geology · organic · abstract/interactive)
generated the pool below. Run artifacts: `.ultra/worlds-shadertoy/`.

## 1. Sources examined

| URL id | Title — author | Confidence | Essence |
|---|---|---|---|
| `lsl3RH` | Warping - procedural 2 — iq | high | Full domain-warp pipeline: sine-noise fbm4/fbm6, two warp stages, q/r-vector palette cascade, fake relief lighting |
| [warp article](https://iquilezles.org/articles/warp/) | Domain Warping — iq | high | The recipe: `f(p+fbm(p+fbm(p)))`, decorrelated offset seeds, coloring from intermediate warp magnitudes |
| `MdSXzz` | Warping - procedural 4 — iq | med | Animated two-level warp → continuously writhing marble/lava-lamp color field; pure 2D, hash noise |
| `Mdl3RH` | Iterations - trigonometric — iq | high | Pickover-popcorn orbit traps: 100-iteration per-pixel dynamical system → molten-glass veined swirls |
| `lss3Df` | Circle pattern — iq | high | Interlaced double grid of superellipse "squircles" morphing circle↔square; trivially cheap, `fwidth` AA |
| `4dlGDN` | Noise blur — iq | high | LIC/directional flow blur: 32-step walk smears a source texture along a vector field — **the field can be real water flow** |
| `Xd2GR3` | Hexagons - distance — iq | med | Analytic hex-grid SDF: skew remap → cell id + exact edge distance; per-cell color, crisp AA edges, near-free |

All six shaders are by Inigo Quilez; Shadertoy default license is **CC BY-NC-SA 3.0**
(confirmed in the mirrored headers). Reusing the *techniques* is unencumbered;
porting code near-verbatim needs attribution and share-alike awareness.

## 2. What the techniques give us, in sandbox terms

- **Domain warping** (article, lsl3RH, MdSXzz) — a *material generator*. Any scalar
  we already have (elevation, water depth, sim fields) can perturb the warp or the
  palette, so terrain reads as marble, smoke, fog, aurora — and the **warp amplitude
  is a single float that works as a "reality distortion" dial** (transitions, events).
- **LIC flow combing** (4dlGDN) — a *filter over an existing color source* that
  makes vector fields visible. We own a real vector field nobody can see today:
  water momentum `(hu,hv)` in `quantitySampler.gb`. Also works with the static
  downhill gradient for dry worlds.
- **Orbit traps** (Mdl3RH) — *living veins/plasma/glow*. Costliest per pixel
  (iteration count is the dial: 100 → 32-50 stays coherent), best gated to masks
  (deep water only, hot zones only).
- **Hex SDF** (Xd2GR3) — *structure for near zero cost*. Basalt columns, coral
  polyps, cellular skin, game boards. Loop-free, AA included.
- **Squircle grids** (lss3Df) — *cells with a continuous shape parameter*
  (circle↔square exponent). Map roundness to any local scalar: dryness, depth,
  elevation, RD value. Cheapest technique of the set.
- **All six are 2D-native or trivially 2D-izable** — no raymarching needed; they
  slot into the per-fragment "color the real sand" model directly.

## 3. How ideas plug in (architecture reality)

Verified against source (see `.ultra/worlds-shadertoy/t1.out` for file:line refs):

- Surface coloring is **one linked program** composed from `SurfaceAdd*.fs` helper
  files, each exposing `addXColor(in vec2, inout vec4)`, called in fixed order:
  base colormap → contours → illumination → water → crust → abyss → reaction →
  physarum → shockwave. Templates: `SurfaceAddCrust.fs`, `SurfaceAddReaction.fs`.
- Fragment data already available: elevation (`heightColorMapTexCoord`,
  `pixelCornerElevationSampler`), water **depth** (`quantity.r − bathymetry`) and
  **momentum** (`quantity.gb`), snow, crust/reaction/physarum samplers, shockwave
  ring uniforms + `shockwaveCc` varying, `waterAnimationTime`.
- GLSL is legacy compat (no `#version`, `varying`/`gl_FragColor`,
  `GL_ARB_texture_rectangle`). All six techniques fit; iq's own code is mostly
  already in this style. `fwidth`/`dFdx` are available.
- **Cautions:** (1) uniform registration/upload is lockstep (`setNumUniforms(33)`
  worst case) — every new uniform touches two ordered lists; (2) render loop is
  frame-driven — waterless animated worlds must schedule redraws (water worlds
  animate free); (3) water grid is 640×480 — budget substeps + overlays together;
  (4) product rule: **never add water automatically** — every flow-driven idea
  below only *reads* the sim.
- New world = `bin/<world>.sh` + `etc/worlds.catalog` + rotation list;
  new pipe knob = one parser branch in `Sandbox.cpp`.

**False alarm, do not propagate:** three passes flagged `bin/neon.sh`'s lowercase
`colormap` token as a dead command. Verified false — `isToken()` is `strcasecmp`
(case-insensitive), `Sandbox.cpp:1830`. Neon's colormap switch works.

---

## 4. Idea catalog

Feasibility: 5 = script/colormap only · 4 = small edit to existing shader ·
3 = new SurfaceAdd layer (+ knob) · 2 = new field sim / multi-system · 1 = research.
★ = synthesis shortlist (see §5).

### Tier 1 — pure config, could ship today (feasibility 5)

**1. Banded Iron / Red Planet** — NEW world. Alternating hematite-red / chert-gray
`.cpt` bands so every contour interval flips color: Martian banded-iron strata;
digging steps through the bands. Plumbing: `tools/make-palettes.py` entry +
`bin/banded-iron.sh` + catalog. *(Pairs later with #22 Agate warp.)* — S

**2. Prismatic Reef** — Coral Lagoon variant or NEW. Bioluminescent palette +
slow continuous `colorCycle` so height bands breathe through the spectrum;
sculpting re-keys which hues sit where. Script-only. — S

### Tier 2 — small edits to existing shaders (feasibility 4)

**3. Fistbump Reality Ripple ★** — system-wide. Inside the expanding shockwave
ring, boost a domain-warp amplitude so the color field visibly *bends* as the wave
passes, settling as it dissipates. Zero new uniforms — `shockwaves[8]`,
`shockwaveRingWidth`, `shockwaveCc` are already in every surface shader. — S

**4. Strata Slabs** — upgrade the existing `dippingBed` feature: feed
`dippingBedDistance` into a per-bed warp-fbm tint so tilted beds read as real
sandstone/shale/limestone grain instead of flat color. No new uniforms. — S

**5. Obsidian Marble Crust** — Lava World. Extend the existing red-water lava
branch of `SurfaceAddWaterColor.fs`: cooling crust becomes black obsidian marble
with writhing orange domain-warp cracks that gutter out as the surface ages and
re-ignite where disturbed. — S

**6. Reaction Current-Smear** — any RD world. Offset the `reactionSampler` lookup
by a 6-10 tap LIC walk along real flow, so Gray-Scott colonies stretch downstream,
wrap obstacles, pool in eddies. Small edit to `SurfaceAddReaction.fs`. — S

**7. Living Cellular Skin** — Twilight/Coral. Quantize the RD field through a hex
cell mask inside `SurfaceAddReaction.fs`: the smooth pattern becomes living tissue
of discrete cells that grow, heal, re-pigment after digging. — S

**8. Plankton Orbit-Bloom** — Bioluminescence. Add an orbit-trap term to
`SurfaceAddCrust.fs`, masked by the crust bloom channel and phased by water depth:
deep pools glow with slow veiny plankton swirls; shallows stay dark. — M

**9. Kraken Ink Warp** — The Abyss. `SurfaceAddAbyss.fs` already receives
`creaturePos[8]`: add warp amplitude falling off with distance to the kraken —
it drags a black ink-warp wake; the whale punches a clear bubble through it. — M

**10. Manganese Nodules** — The Abyss. Squircle-scatter dark polymetallic nodules
on deep flats (density gated by depth-below-`abyssSeaLevel` + flatness), with a
faint metallic glint. Extends the abyss composite. — S

### Tier 3 — new SurfaceAdd layer + knob (feasibility 3)

#### Flow-comb family (one LIC layer, per-world sources) — the momentum unlock

**11. Molten Flow Combing ★** — Lava World / Hydrothermal. Lava color smears into
ropey pahoehoe streaks along actual flow: fast channels comb into bands, dammed
pools curdle into stagnant swirls, re-combing live as you dig. 12-16 taps. — M

**12. Current-Combed Kelp ★** — Kelp Forest. Procedural kelp-blade noise combed
along `quantity.gb`: blades stream down a poured channel, lie flat along currents,
sway gently in still water. — M

**13. Plankton Wake** — Bioluminescence. Glow source (crust bloom) combed along
flow and gated by flow *magnitude*: drag a hand through water and a comet-tail of
light follows, fading as flow dies. — M

**14. Lagoon Current Comb** — Coral Lagoon. Comb the reef colormap itself along
flow — wet-silk streaks that make invisible lagoon currents legible. — M

**15. Slickrock Striations** — NEW "Painted Desert". Dry-world variant: comb an
ochre sandstone palette along the *downhill gradient* — Antelope-Canyon crossbed
arcs that re-carve when you cut a wall. No water needed. — M

**16. Hydrothermal Shimmer** — Hydrothermal Vents. Heat-haze LIC combing radially
up/out from the deepest points + rising squircle bubbles that pop where flow is
strongest: the vents genuinely look boiling. — M

#### Warped-marble family (one warp layer, many palettes)

**17. Petramorph ★** — system-wide base-layer upgrade. Elevation-keyed warped-fbm
material skin: pale quartz peaks, dark basalt valleys, veins that wrap whatever
you build. The q/r-vector coloring gives depth no flat colormap has. — M

**18. Nebula Marble** — Twilight Zone. lsl3RH's exact pipeline with elevation +
water depth injected into the pre-warp: violet marble spines on ridges, dark
void pools ringed in cyan; optional relief term from the real height gradient. — M

**19. Aurora Veil** — NEW world. Green-violet aurora curtains (q/r coloring for
the pink fringes) draped brightest over ridgelines, breathing without water.
Needs the scheduled-redraw caveat handled. — M

**20. Valley Nimbus** — NEW world. Marbled fog that pools in low ground exactly
like valley mist — thick and writhing in basins, clear on peaks; drifts slowly. — M

**21. Lava Lamp** — NEW world. Pure psychedelia: writhing blob field with
`colorCycle` blacklight palettes; hills become slow color continents you reshape
by hand. — M

**22. Agate Geode** — NEW world. Concentric chalcedony bands hugging the elevation
contours, warped like real banded agate — digging cuts a fresh lapidary slice.
Reuses the contour plumbing; pairs with #1. — M

**23. Mycelial Bloom** — NEW world (builds ON Physarum). Recolor the physarum
trail network with domain-warp marble: glowing fungal veins that pulse where
agents run, fruiting nodes at high density, flooded veins rot to violet. — M

#### Hex-SDF family

**24. Basalt Causeway ★** — NEW world + Lava enhance. Giant's-Causeway columnar
basalt: hex columns tinted per-cell, hairline cracks glowing ember near lava/heat,
packing tighter on steep slopes; digging exposes fresh column tops. Near-free. — M

**25. Coral Polyp Honeycomb** — Coral Lagoon. Submerged hex polyps "open" (bright
centers, glowing rims); cells raised above water bleach and close; reflooding
reopens them cell-by-cell. — M

**26. Honeycomb Realm** — NEW world. Sculpting-as-game: raise sand in a hex to
ignite it to a claimed hue; fistbump sweeps ignition waves across the comb.
(Persistent two-player claims would need a small state field → feasibility 2.) — M

**27. Neon Crystal Lattice** — Neon. Synthwave hex/squircle lattice, cells
brightening with elevation, contour lines as circuit traces — gives Neon a real
identity beyond its palette. — M

**28. Glacier** — NEW world. White firn on high ground, deep-blue ice below,
foliation combed along the fall line, steep faces tearing into cyan-glowing
hex-faceted crevasse fields. Hex + gradient-comb hybrid. — M

#### Squircle family

**29. Salt Playa ★** — NEW world. Dry ground crusts into salt polygons with
raised white rims; poured water dissolves them to mud, and as it recedes the
crust re-crystallizes cell-by-cell along the shoreline. Dryness = inverse depth,
already in-shader. — M

**30. Breathing Polyps** — Coral/Bioluminescence. Interlaced squircle polyp bed
whose breathing (shape morph) is driven by the RD field; a shockwave clenches a
ring of polyps shut. — S

**31. Bubble-Wrap** — system-wide overlay. Cell roundness = local elevation:
pile sand and gems inflate to glossy bubbles, dig and they pop flat to squares —
tactile feedback for sculpting. — M

#### Orbit-trap family

**32. Abyssal Nebula** — Bioluminescence/Abyss. Orbit-trap light-organism swirls
gated to deep water only (early-out elsewhere pays for the iterations); deepen a
basin and the glow intensifies and slows. — M

**33. Obsidian Bloom** — Hydrothermal. Around hot low pools the sand glazes to
black volcanic glass with molten-amber filaments swimming beneath the surface,
pulsing with depth. — M

**34. Neon Plasma Veins** — Neon. Tesla-coil skin: magenta/cyan filaments that
thicken and accelerate over piles, thin out on flats; animates without water. — M

**35. Blacklight Orbit** — NEW world. Full-sandbox molten-glass psychedelia,
elevation warping the phase, wet cells pushing into hotter palette bands;
iteration-count uniform as the quality dial. — M

#### Interaction / transitions

**36. Domain-Warp World Dissolve ★** — the world-SWITCH moment. `worldTransition`
pipe command ramps a global warp amplitude 0→high→0 over ~2 s; scripts swap
`colorMap` at peak distortion, so each world liquefies and the next
re-crystallizes out of the swirl. One ramp uniform upgrades all 9+ worlds. — M

**37. Portal Vortex** — NEW world / pattern. Dig below a threshold and a swirling
portal opens in the hole — warp amplitude ramps with depth-below-threshold, so
deeper = more violent; filling it closes the portal. Per-pixel test, no global
min-finding. — M

### Tier 4 — bigger swings (feasibility 2)

**38. Tectonics** — NEW world. Drifting marbled plates with faults that ignite
along ridge crests. Shader-only version is doable (hash-driven drift); *persistent*
plate state wants a small field sim (CrustField template). — L

**39. Honeycomb Conquest** — #26 with persistent per-cell claim state → tiny
ping-pong field; two-player territory game driven by sculpting. — L

---

## 5. Synthesis shortlist (recommended narrowing order)

1. **Fistbump Reality Ripple (#3)** — smallest effort-to-wow ratio on the list;
   zero new uniforms; makes an existing feature feel supernatural.
2. **Domain-Warp World Dissolve (#36)** — one mechanism, every world switch
   becomes a showpiece; also the natural first "warp amplitude" plumbing to build,
   which #3, #9, #37 then reuse.
3. **Molten Flow Combing (#11) then Current-Combed Kelp (#12)** — the LIC layer is
   the single highest-leverage new build: it exposes real sim data (momentum)
   nobody can currently see, and five worlds (#11-16) reuse it with only source/
   gate changes.
4. **Basalt Causeway (#24)** — iconic geology look at near-zero GPU cost; doubles
   as a Lava World enhancement.
5. **Salt Playa (#29)** — charming, cheap, and its dry↔wet crust cycle showcases
   the water sim without touching it.
6. **Petramorph / Nebula Marble (#17/#18)** — one warp layer, many palettes; the
   biggest upgrade to how *every* world's base terrain reads.
7. **Prismatic Reef + Banded Iron (#1/#2)** — zero-risk script-only wins to ship
   while anything above is in flight.

Build-order logic: #36 and #3 share the warp-amplitude uniform; #11-16 share the
LIC layer; #24-28 share the hex helper; so the first three builds unlock ~15 of
the 39 ideas as palette/gate variants.

## 6. Idea → technique coverage

| Technique | Ideas |
|---|---|
| Domain warp (article/lsl3RH/MdSXzz) | 3-5, 9, 17-23, 36-38 |
| LIC flow comb (4dlGDN) | 6, 11-16, 28 |
| Hex SDF (Xd2GR3) | 7, 24-28, 39 |
| Squircles (lss3Df) | 10, 16, 27, 29-31 |
| Orbit traps (Mdl3RH) | 8, 32-35 |
| Config/colormap only | 1, 2 |

No idea duplicates the 12 pattern-preview candidates (`docs/pattern-previews/`);
#6, #7, #23, #30 deliberately build *on* the existing RD/Physarum sims, and #4
builds on the existing dipping-bed feature.
