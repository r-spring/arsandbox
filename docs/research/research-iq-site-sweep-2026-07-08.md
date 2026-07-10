# iquilezles.org full-site sweep → new sandbox ideas

Date: 2026-07-08. Status: brainstorm pool #2 — companion to
`research-shadertoy-worlds-brainstorm-2026-07-08.md` (the "39-catalog").
Everything here is NEW relative to that catalog; reference these as **IQ-n**.

Method: all of Inigo Quilez's articles were mirrored locally (145 pages — every
entry on the /articles/ index; the other 17 index links are external/social).
Every article was digested into a one-block technique inventory
(`.ultra/iq-sweep/t1-t4.out`: slug | title | essence | sandbox hook), coverage
and accuracy were independently verified (145/145 accounted for, 8/8 spot-checks
passed, 19 skips all confirmed out-of-scope: VR, build tooling, CPU optimization,
site meta). Two ideation passes then mined the inventory, deduping against the
39-catalog. 34 raw ideas → 30 after merging overlaps.

Feasibility: 5 = script/colormap only · 4 = small edit to existing shader ·
3 = new SurfaceAdd layer (+ pipe knob) · 2 = new field sim / multi-system ·
1 = research. ★ = shortlist (§8).

---

## A. Terrain intelligence & lighting (the "stop looking flat-painted" pack)

**IQ-1. Sun & Cast Shadows ★** — f3, M — `terrainmarching`, `rmshadows`
A virtual sun at a scripted sky angle: ridges throw soft shadows across the sand
behind them, sweeping as you reshape terrain or move the sun (a scripted "day"
rakes shadows across the box). Not raymarching a camera — a short 2D march of the
*real* height texture toward the sun azimuth (~16-24 taps), with soft penumbra
from the closest-approach trick. New layer + `sunAngle` pipe command.

**IQ-2. Crevice & Basin Ambient Occlusion ★** — f3, M — `ssao`, `multiresaocc`
Pits, cracks and bowl interiors darken softly the way real dirt shades its own
hollows — fine-crevice term × blurred wide-basin term (iq's multiply-across-
scales). Every existing world gains sculptural depth from one layer that reads
only elevation. Pairs with IQ-1 as the lighting foundation.

**IQ-3. Chiseled Relief** — f4, S — `gradientnoise`, `morenoise`, `derivative`
Near-free micro-detail: low-amplitude fbm that returns its *analytic derivative*
perturbs the surface normal, so flat sand picks up wind-carved striations under a
raking light. Small edit to the illumination path; no extra texture taps.

**IQ-4. Landform Classifier Tint** — f3, M — `derivative`, `normalsSDF`
Curvature signs classify every patch as ridge / valley / saddle / flat / steep
and tint or hatch it — an instant geomorphology map, and a reusable per-fragment
class signal other layers can consume (snow only on ridges, colonies only on
flats).

**IQ-5. Drainage & Watershed Overlay** — f3, M — `derivative`, `voronoilines`
Shows where water *would* flow without adding any: bright threads trace valley
bottoms (flow convergence), cool divide-lines follow ridge crests. Sculpt a hill
and the drainage re-routes live. Strong teaching overlay; product-rule safe.

**IQ-6. Sun-Aspect Melt & Drying** — f2, M — IQ-1 + `sigmoids`
Couple the sun-exposure term into the existing snow-melt/evaporation math:
snow lingers on shaded aspects, wet sand dries faster in sunlight. A believable
microclimate that only ever *removes* snow/water.

**IQ-7. Compass Flow Arrows** — f3, M — `noatan`, `derivative`
A sparse grid of small arrows snapped to 8 compass directions (atan-free)
showing real water momentum (`quantity.gb`) — or downhill aspect in dry worlds.
The legible, diagnostic complement to the 39-catalog's decorative LIC combing.

## B. New material & structure worlds

**IQ-8. Cracked Earth / Watershed Basins ★** — f3, M — `cellularffx`,
`voronoilines`, `smoothvoronoi`
Irregular Voronoi cells with *correct* equal-width border distance (F2−F1):
dried-mud plates, cracked lakebed, tectonic terranes — each cell its own mineral
tint, cracks migrating as sculpting (or shockwaves) moves seed points. Distinct
from the catalog's regular hex lattice: organic, irregular partitioning.

**IQ-9. Terraced Fold World** — f3, M — `menger`, `sdfrepetition`
Elevation quantized into crisp rice-paddy/ziggurat steps, with a Menger-style
fold stamping self-similar sub-terraces inside each step; a radial fold variant
gives snowflake symmetry around a seed point.

**IQ-10. Blockworld** — f3, M — `distfunctions2dlinf`, `voxellines`, `noatan`
The sand snaps into a chunky voxel look: elevation banded into cubic steps, L∞
(max-norm) square cells, dark edge lines + fake face shading from neighbor-level
comparisons, flow quantized to blocky 45° channels. Deliberate low-poly aesthetic
nothing in either catalog covers.

**IQ-11. Eroded Shorelines** — f4, S — `fbmsdf`, `distance`
Contours, snowlines and shorelines grow crisp fractal fringes — fbm detail
smooth-unioned onto the boundary SDF *only near the zero band*, so edges look
crumbly/eroded while staying uniform-width elsewhere. Small edit to existing
threshold logic.

**IQ-12. Survey Grid / Blueprint** — f3, S — `checkerfiltering`,
`filterableprocedurals`, `bandlimiting`
Analytically-filtered checker/grid overlay that stays razor-sharp on steep slopes
and never shimmers under the projector — a CAD/blueprint world and a calibration
mode in one.

**IQ-13. Halftone / Dither World** — f4, S — `sfrand`, `bandlimiting`
Vintage-newspaper or Game-Boy rendering: tiny palette + ordered-dither dots that
grow/shrink with elevation. (The *aesthetic* sibling of quality fix IQ-25.)

**IQ-14. Kaleidoscope Mandala** — f3, M — `msetsymmetry`, `sdfrepetition`
Fold fragment coordinates into a wedge (angular mod + reflect) before sampling
color/fields: whatever you sculpt in one wedge echoes across six or eight — a
living sand mandala; a fistbump blooms a perfectly symmetric radial burst.

**IQ-15. Interference Ripples / Cymatics** — f3, S — `trigfunctions`, `fm`
Sum a handful of radial cosine waves centered on shockwave rings and peaks;
crossings interfere into shimmering moiré lattices. Phase can integrate water
momentum (FM) so ripples speed up in current. Multi-source superposition — a
different grammar from the single expanding ring.

## C. Atmosphere, light & palette

**IQ-16. Cloud Shadows & Valley Fog ★** — f3, M — `dynclouds`, `fog`
Soft overhead cloud shade drifts across the whole box while a real
extinction+inscatter fog model pools mist in low ground. Sells an open sky above
the sand; unlike the catalog's marble-as-fog, this is a lighting model.
(Waterless worlds need the scheduled-redraw path.)

**IQ-17. Radiance Wash (fake GI)** — f2, M — `simplegi`, `gamma`
A small ping-pong field iteratively diffuses emissive color (lava heat, crust
bloom, neon piles) across neighboring sand so bright things spill light onto
their surroundings — halos that follow the source.

**IQ-18. Spectrum Engine — live cosine palettes ★** — f4, S — `palettes`
Kill `.cpt` authoring: iq's `a + b·cos(2π(c·t+d))` palette, either (a) evaluated
CPU-side into the existing 256-entry colormap texture via a new `cosinePalette`
pipe command (f4), or (b) evaluated in-shader for banding-free infinite gradients
(f4 small edit). Four color knobs per world, scriptable and animatable — every
future color idea becomes config.

**IQ-19. Orbit-Density Nebula** — f2, L — `budhabrot`, `popcorns`, `ifsfractals`
A Buddhabrot-style *accumulation buffer*: thousands of chaotic orbits splat
density into a ping-pong field over seconds, forming slowly-building luminous
nebulae over deep basins. The stochastic-density opposite of the catalog's
deterministic per-pixel orbit traps.

## D. Simulation & games on real terrain

**IQ-20. Gravity Marbles ★** — f2, M — `popcorns`, `derivative`
Toss glowing marbles (a control-pipe command / hand event) and they roll downhill
on the real sand — streaming down channels, pooling in basins, revealing shape
through motion with zero water. A density-field advection sim (a = −∇elevation),
rendered as bright specks with short trails.

**IQ-21. Terrain Colony (Game of Life)** — f2, M/L — `gameoflife`
A discrete cellular-automaton colony (blinkers, gliders, still-lifes) that
spreads on gentle fertile ground, refuses cliffs, drowns in floods, stays below
the snowline. A different visual cadence from the continuous RD/physarum sims;
CrustField is the plumbing template.

**IQ-22. Kingdoms (geographic Voronoi)** — f2, L — `cellularffx` + elevation cost
Drop capital seeds by hand; territories grow under an elevation-*weighted*
distance so borders settle along ridgelines like real geography. Fistbump near a
border = conquest event. (Persistent claims need a small state field.)

**IQ-23. Creature Ground Footprints** — f4, S — `sphereproj`, `sphereshadow`
The abyss whale/kraken gain correctly-shaped elliptical contact shadows that
grow/shrink with their depth — instant physical presence, computed from the
`creaturePos` uniforms already uploaded to `SurfaceAddAbyss.fs`.

**IQ-24. Overlay Declutter** — f4, S — `sphereocc`
CPU-side sqrt-free circle-occlusion tests fade out game markers hidden behind
bigger/closer ones, keeping dense fish/creature overlays readable. Pure
`AbyssGame` logic, no shader work.

## E. Quality & calibration (invisible wins)

**IQ-25. Anti-Banding Dither ★** — f4, S — `sfrand`, `gamma`
±0.5-LSB hashed dither at the tail of the composite kills projector color
banding on every smooth gradient, in every world, for a few lines of shader.
Arguably the best effort-to-benefit ratio in this document.

**IQ-26. Filtered Contour Lines** — f4, S — `filterableprocedurals`
Replace the contour threshold with an analytic box-filtered pulse: even-width,
shimmer-free contour lines on steep slopes — trustworthy enough to measure with.

**IQ-27. Multiscale Kinect De-Noise** — f3, M — `wavelet`, `texture`
A wavelet-style average/detail split suppresses top-band sensor fizz before
normals/contours sample the height texture (plus quintic-weighted bilinear
reads). The foundation IQ-1/2/3/4 sit on; exposes a `heightSmooth` knob.

## F. Motion & transitions

**IQ-28. Whirlpool & Vortex Skin** — f3, M — `deform`, `tunnel`
Classic plane-deformation LUT math (r' = a/r tunnels, θ += k/r whirlpools)
applied to the *material's* lookup coordinates over pits and pools: paint spirals
into a drain above a dug hole while the sand stays still. Analytic spiral
geometry — a different mechanism from the catalog's fbm-amplitude Portal Vortex.

**IQ-29. Whirlpool / Tunnel Frame Transitions** — f3, M — `deform`, `tunnel`
The same math applied to the *finished frame's* coordinates as a post-warp: world
switches (or fistbumps) suck the whole projected image into a vortex and release
it. Complements the 39-catalog's palette-dissolve transition with a geometric one.

**IQ-30. Echo / Comet Trails** — f2, M — `feedbackfx`
A temporal feedback buffer (decayed, slightly rotated/zoomed previous frame +
fresh bright sources): hands, shockwaves and fast water leave glowing
after-images with real momentum. A general "persistence" switch any world can
enable.

---

## G. Mix-and-match packs (combos worth building as units)

- **Lighting Foundation Pack** — IQ-27 → IQ-2 → IQ-1 → IQ-3 → IQ-25 (denoise,
  AO, sun shadows, micro-relief, dither). One-time investment that upgrades all
  ~50 ideas across both documents; after this, every "material" world doubles in
  perceived quality.
- **Cartographer World** — IQ-5 + IQ-7 + IQ-12 + IQ-26 + IQ-4: a living survey
  map (drainage threads, flow arrows, blueprint grid, measurable contours,
  landform tints). Educational flagship.
- **Retro Pack** — IQ-10 + IQ-13 + IQ-18: Blockworld shapes, halftone shading,
  cosine-palette Game-Boy ramps — three swappable retro worlds from shared parts.
- **Cracked-Earth Geology** — IQ-8 + IQ-11 + catalog #29 (Salt Playa): voronoi
  mud plates whose cracks fringe fractally and whose crust re-crystallizes as
  water recedes.
- **Sky World** — IQ-16 + IQ-6 + IQ-1: cloud shade + aspect-driven melt +
  sweeping sun = a day-cycle weather world with zero added water.
- **Arcade Layer** — IQ-20 + IQ-22 + IQ-23 + IQ-24: gravity marbles rolling
  through voronoi kingdoms while creatures press real shadows into the board.
- **Event FX Bundle** — IQ-29 + IQ-30 + IQ-15 + catalog #3 (fistbump warp
  ripple): every gesture gets geometry (vortex), persistence (trails) and
  physics (interference) options.
- **Palette Infrastructure** — IQ-18 + IQ-25 first; both are S-effort and make
  every subsequent color decision cheaper and better-looking.

## H. Shortlist

1. **IQ-25 Anti-Banding Dither** — smallest change, universal visible win.
2. **IQ-18 Spectrum Engine** — turns colormap design into live scriptable knobs.
3. **IQ-1 + IQ-2 (with IQ-27 underneath)** — the lighting foundation; the single
   biggest perceived-quality jump available to the project.
4. **IQ-8 Cracked Earth** — the strongest genuinely-new material world.
5. **IQ-20 Gravity Marbles** — motion that *explains* the terrain; huge
   crowd-pleaser potential, no water involved.
6. **IQ-16 Cloud Shadows & Valley Fog** — atmosphere no current world has.

## Appendix — coverage

Inventory: `.ultra/iq-sweep/t1.out … t4.out` (145 blocks). Mirror:
`.ultra/iq-sweep/site/articles/` (2.6 MB HTML). 19 articles marked SKIP
(VR/stereo, demoscene production, C++/CPU optimization, site meta) — each with a
recorded reason, all independently audited. Article count note: the /articles/
index lists 162 hrefs; 17 are external links (social/donate), leaving 145 real
articles, all covered.
