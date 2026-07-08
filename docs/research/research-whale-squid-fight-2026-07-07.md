# Research: SDF/shader techniques + game-feel/AI for a whale-vs-squid bite / grapple / swallow fight

**Date:** 2026-07-07
**For:** AR-Sandbox "Into the Deep" `AbyssGame` — implementing a visible predator kill:
whale bites the squid (jaw closing on it), squid attacks with tentacles (lash/grab), whale
wins and ingests the squid (swallow, squid vanishes into the mouth).
**Target render surface:** a single real-time GLSL 1.20 fragment shader
(`share/Shaders/SurfaceAddAbyss.fs`) compositing 2D oriented SDF creatures onto the sandbox
water surface, driven by per-creature CPU state in `AbyssGame.cpp`.

> **Provenance / confidence note.** This report was produced by a tiered deep-research
> workflow (sonnet sweep → haiku per-URL extraction → sonnet analysis → sonnet 3-vote
> adversarial verification → opus gap-critic). The run was killed twice by an account
> monthly-spend limit and once by the workflow's 1000-agent cap, **after** the sweep and
> extraction stages completed. Salvaged from the run journal: **313 structured findings from
> 101 pages that agents actually fetched, and 107 completed verification verdicts (64
> confirmed, 38 corrected, 3 refuted, 2 unverifiable — overwhelmingly positive).** Every
> citation below traces to a URL an agent fetched. All 101 sources passed a `curl` health
> check (0 dead; 7 return bot-protection codes to `curl` but are live pages the agents read).
> What did **not** complete: the gap-loop rounds 2–3 and full verification of every finding.
> So treat high-confidence + verified claims as solid, and the design/juice recommendations
> as well-sourced professional consensus rather than exhaustively cross-checked fact.

---

## Answer first (the 12 things that matter for implementation)

1. **The jaw bite is a `mouthOpen` scalar driving an SDF wedge carve + gape lines — which
   already exists in this codebase.** The proven cheap recipe is: carve the mouth with boolean
   subtraction `max(-cavity, body)` (order-dependent — get it backwards and you carve the head
   out of the mouth) [39][37][65], rotate the lower jaw around a hinge pivot via an `atan`/angle
   term whose `time` input you replace with a **bite-progress** parameter [65][16], and use
   `smin` (not hard `min`) between the jaw halves so the hinge shows no seam [37]. `smoothstep`
   every edge so nothing aliases as the jaw moves [37][65]. Sperm-whale anatomy says **only the
   lower jaw needs to move** (upper teeth are vestigial) — halving the moving geometry — and the
   real white band near the teeth is a ready-made telegraph you can brighten before the bite [79].

2. **The tentacle lash/grapple is a chain of joint positions turned into a union of capsule
   SDFs.** Compute the joints on the CPU with Verlet integration + distance ("stick") constraints
   solved by a few relaxation passes [47][95][94][67]; more passes = stiffer (grapple hold), fewer
   = whippier (lash) — one knob for two feels [67][95]. Feed the joints to the shader as a small
   uniform array and let the per-pixel SDF union draw them [67]. In a pure-shader variant, fake a
   travelling wave by phase-shifting a shared `sin` by each segment's arc-length/index [72][18].
   Real squid biomechanics justify **two mechanically distinct moves on the same limb**: a
   near-instant ballistic *lash* (20–40 ms, >2 m/s, ~250 m/s²) and a slower, higher-force *wrap/
   grapple* [59][49][80][127-in-report].

3. **The swallow-and-vanish is two stacked effects: a vacuum warp toward the mouth point + a
   directed dissolve.** Pull the squid's silhouette toward the mouth with a radial/pinch
   displacement (translate sample coords toward the point, falloff by distance) [73][33], optionally
   add a twirl for a "down-the-gullet" spiral [73][33], then make it actually disappear with a
   noise-thresholded clip/dissolve whose cutoff you animate 0→1 [97][10][75][17]. Bias the dissolve
   **directionally** (drive the threshold by distance-to-mouth, not pure noise) so the squid
   recedes head-first into the jaw rather than fading uniformly [97][75][50]. Pace the swallow
   **slower** than the preceding strike [82], and leave a lingering ink/bubble residue after it's
   gone [66][60].

4. **Compositing two creatures without a seam = smooth-min the distance fields**, `smin(dWhale,
   dSquid, k)` with `k` = how fused they look; animate `k` up as the jaw closes [98][32][31]. Two
   gotchas: (a) **never switch the blend parameter discretely by body-part ID — it reintroduces
   the exact seam you're avoiding**; vary it smoothly [36]; (b) standard `smin` double-counts
   overlaps and bulges (`smin(a,a) ≠ a`) — fine for a fast bite, but if you stack many overlapping
   tentacle segments on the same prey patch you may need the negative-weight correction [98]. A
   `vec2` `smin` returns a blend weight you can reuse to `lerp` the two creatures' *colors* at the
   same seam, so textures fuse where geometry fuses [20].

5. **Hit-stop is the single highest-value juice technique and you already have the hook for it.**
   Freeze the jaw + squid at the contact frame for ~7–12 frames (light lash shorter, jaw-clamp
   longer, up to a near-1 s beat for the swallow finisher) [15][53][9]. Concrete numbers: ~0.2 s /
   ~12 frames as a starting point [53]; beat-'em-up range 2–11 frames [63]; Guilty Gear ~7 (light)
   /10 (heavy), DBFZ up to 1 s for finishers [9]. Freeze **only attacker + victim**, keep water/
   particles/camera running [100][63][69]. Implementation in this shader = hold the animation-time
   uniform that drives the jaw/tentacle SDF for N frames, then resume [81][53].

6. **Screen shake should be a decaying `trauma∈[0,1]` value, shake = trauma² or ³ (so only big
   hits shake hard), offsets sampled from Perlin noise (not per-frame random) so it survives the
   hit-stop freeze gracefully.** In 2D, combine translational + rotational shake [4][7]. **But**
   make it tunable/disable-able — camera shake is a documented motion-sickness trigger [51]. (In
   this project the "camera" is a fixed projector; a shake would move the whole projected image, so
   treat this as optional/subtle — see handoff.)

7. **Structure the fight as an explicit small state machine** (approach/telegraph → strike →
   grapple-hold → swallow → recovery), each phase firing its own juice, rather than one continuous
   blend [159][103][3]. This codebase already has exactly this shape (`WHALE_ENGAGE → WHALE_FIGHT →
   resolveFight`). Real squid predation gives the same template biologically: orient → slow
   approach (the telegraph window) → fast committed lunge+strike → reel-in → arm-wrap subdue →
   ingest [109][80][124-in-report].

8. **Telegraph the strike and make it *legible*, not just visible.** A deliberate wind-up delay
   *is* the telegraph [84]; it must map 1:1 to a specific avoid/counter action [84], last longer
   than ~0.3 s human reaction latency (up to ~3 s for first-timers) [56], and be visually distinct
   from the creature's constant idle motion or players won't read it [56]. Escalating-tempo cues
   work (the real sperm whale's echolocation clicks accelerate into a "buzz" right before a
   strike — a natural rising telegraph) [78].

9. **Give the fight an escape/struggle path and a post-attack vulnerability window.** F.E.A.R.-
   style plans re-validate preconditions continuously, so a bite can be *interrupted* if the prey
   breaks free mid-grapple [83]; enemies should expose a ~0.25–1 s vulnerability window after an
   attack [2]. This maps to the existing `huntEscapeChance` knob and a "squid inks and jets away"
   escape.

10. **Ease everything; linear lerps read as flat.** Use ease-in snap for the bite, overshoot-and-
    settle for the tentacle wrap and jaw recoil (follow-through / overlapping action), slow-in/
    slow-out for weight [81][89][148-in-report]. One study found abrupt *non*-interpolated pose
    snaps can read as *more* impactful than smooth tweens [9] — so a hard jaw-snap is legitimate.

11. **Performance: you're fragment-bound, so budget primitives.** Whole creatures fit in ~32 SDF
    primitives [42]; use bounding-sphere early-exit (reuse body shapes you already have as the
    bounds — an 8× speedup was measured) [43]; exploit bilateral symmetry (`p.x=abs(p.x)`) to
    halve jaw/tentacle-pair cost [42][37]; avoid discrete per-part branching (expensive on
    integrated GPUs) [43][116]; prefer a precomputed noise *texture* over procedural noise for the
    dissolve on weak GPUs [75]; consider `discard`-free dissolve (branch-test) since `discard`
    disables early-Z on many GPUs [85]. This shader already has the squared-distance early-out.

12. **The swallow is a rare climactic event, so it earns the most juice — but don't over-juice.**
    Rarer actions warrant more elaborate feedback [81]; reserve the full stack (hit-stop + shake +
    particles + slow-mo + lingering residue) for the actual ingestion, lighter effects for near-
    misses [101][81]; and every flourish must *echo the mechanic* (read as "predator caught and is
    consuming prey"), not be decorative noise [81][100].

---

## 1. Jaw-close bite in a 2D SDF fragment shader

**Core carve.** A mouth is carved from a head/jaw silhouette by boolean subtraction
`opSubtraction(a,b) = max(-a, b)` [39]. This is **order-dependent** — the single most-cited
gotcha — swap the operands and you carve the jaw out of the mouth cavity instead of the reverse
[39]. `thebookofshaders` phrases the same idea directly in jaw terms: the open gap between two
jaw halves is `max(dist_to_upper_jaw, dist_to_lower_jaw)` [65]. Assemble multi-part bite geometry
(upper jaw + lower jaw + teeth) with `min()` union [37].

**Making it open/close.** Two proven drivers:
- **Angle/hinge.** `atan()`-based angular modulation of a shape's radius with a `angle + time`
  term animates rotation around a hinge point; replace `time` with a **bite-progress** scalar to
  swing the jaw open and snap shut around the pivot [65]. You must first remap coordinates so the
  hinge sits at the local origin before applying the rotation [65]. If you scale the shape, multiply
  the resulting distance by the scale factor or the field's distance semantics (and your anti-
  aliased edges) break [96].
- **Bezier control point.** Daniel Chase Hooper's animated character builds the mouth as a
  distance-to-Bezier curve with 3 control points and animates opening by moving just the **middle
  control point** vertically (`vec2(-.05, 0.5 + cos(time)*.1)`) — drive that offset by bite-phase
  instead of `cos(time)` for a hinge-like motion with one scalar [16]. Caveat: that tutorial's
  "mouth" is a topology deformation, not a true hinge with contact timing — adapt, don't copy [16].

**Seamless jaw hinge.** Use `smin`/`smax` between the jaw halves rather than hard `min`/`max` so
the hinge shows no crease as the mouth opens [37]. Reference `smin`:
`float smin(float a,float b,float k){float h=clamp(0.5+0.5*(b-a)/k,0.,1.);return mix(b,a,h)-k*h*(1.-h);}` [37].

**Teeth accents.**
- Procedural tooth row via **domain repetition (modulo) of a parabola SDF** per tooth — Hooper
  uses parabola param `k=38`, tooth width `0.065`, curve `pow(pixel.x+.09,2.)*1.5-.34` repeated
  along the jaw line [16].
- SDF segments/curves are **infinitely thin** — subtract a small constant (e.g. `- 0.02`) to give
  teeth/gum-line visible thickness [37].
- Teeth can be carved with **hard** `max(d1,-d2)` (sharp, defined) while the mouth cavity uses the
  **smoothed** `smax` (organic) — the contrast reads as "sharp teeth in a soft mouth" [27].
- The **onion/annular** operator `abs(d)-r` makes concentric ring shells usable as a serrated
  bite-rim accent instead of modelling each tooth [41].
- A tongue/inner-mouth element with its own Bezier + sine-offset motion (out of phase with the
  jaw) adds depth/juice [16].

**Cheap symmetry & rounding.** `opSymX` (`p.x=abs(p.x)`) authors only half a symmetric jaw/beak
[37]. Uniform rounding `d - r` softens the silhouette per-frame without recomputing the base
shape and preserves the gradient direction [40][41].

**Honest caveat (verified, load-bearing):** none of the canonical SDF references
(iquilezles distfunctions/distfunctions2d/distgradfunctions2d, ronja, thebookofshaders) actually
document *bite-timing* or biomechanical jaw deformation — they give the static primitives; the
open→close→hold→release *curve* must be authored separately [40][41][96][65]. **This is good news
for the AR-Sandbox: that curve already exists** in `sdWhale`'s `mouthOpen` + `AbyssGame`'s jaw
easing (see handoff §2).

*Confidence: high. The carve/hinge/teeth/smin primitives are cross-source verified; the "no source
gives the timing curve" limitation is explicitly stated by the sources themselves.*

## 2. Tentacle lash / wrap / grapple

**Architecture (dominant, cross-source): a Verlet chain → SDF capsules.** Model the tentacle as N
point-particles joined by fixed-distance ("stick") constraints, resolved by repeated relaxation
passes (Jakobsen / Position-Based Dynamics), driving the lead point from the target and letting
the rest follow [47][95][94][67]. Verlet tracks only current + previous position (no velocity),
cheaper and more stable than Euler [47][45][95]. The stick solve is symmetric: push both linked
points by half the offset each step [94]. **Angular constraints across three consecutive points
prevent the chain self-intersecting** — essential for a wrap that curls around prey without
crossing itself [94]. Then the resolved joints become the input to a **union of capsule/segment
SDFs** drawn in the fragment shader — pass a small uniform array of joint positions/radii each
frame and let the per-pixel SDF do the rest (no per-frame geometry rebuild) [67][248-in-report].

**One knob, two feels.** Constraint-iteration count = stiffness: **more passes → rigid grapple
hold, fewer passes → whippy lash** [67][95]. Damping (0.90–0.99) tunes whip snap-back; pin the
root point (stiffness 1.0) to attach the chain to the squid body [94].

**Pure-shader (no CPU sim) variant.** Drive segment bend/offset with phase-shifted `sin` waves;
remap `(sin(t)+1)/2`, use `TAU=6.28318…` for period [72]. **Feed each segment's arc-length/index
as a phase offset into one shared `sin`** to fake a travelling lash wave even though all pixels
evaluate simultaneously [72][18]. This is the closest-to-single-fragment-shader option and matches
what `sdKraken` already does (its 8 arms are a `cos(8θ+animPhase)` polar field; the 2 feeding
tentacles are per-segment sine writhe).

**Choreography — distinct curve per phase.** Use different timing profiles for extension,
retraction, and pulling, not one uniform curve [68]. Real cephalopod motion gives the template:
a **bend forms at the base and propagates toward the tip while the arm elongates** (a travelling-
bend-plus-stretch, not a rigid swing) [80]; helical muscle layers twist the wrap direction based
on prey orientation, so compute wrap twist *procedurally* from the relative angle to the target
[80]. After the club contacts prey the stalk **buckles/recoils** — a natural impact-overshoot beat
before transitioning to the wrap state [59].

**Two mechanically distinct attacks on one limb (biologically grounded).** Squid tentacles are a
fast, low-force "javelin" (transverse muscle shortens up to 17 lengths/s) used to *strike and
latch*; the eight arms are slower, higher-force tools used to *grip/subdue/reel in* [80][127-in-
report][189-in-report]. Design the lash as near-instant/ballistic and the grapple-wrap as slower
and force-graded — different motion profiles / substates on the same rig [80][189-in-report].

**Real strike numbers (for ease-curve calibration).** Full extension in **20–40 ms**, **40–80 %
elongation**, peak velocity **>2 m/s**, peak acceleration **~250 m/s²**, strain rate 23–45 s⁻¹
[59][49][80]. Faster than a blink → design it as a **long telegraph + near-zero-duration strike**,
not a slow visible swing [80][109]. There is **no elastic latch** (unlike mantis shrimp) — model
it as instant-on actuation (sharp onset, no compress-then-release) [49][48]. Elongation is
**volume-conserving**: ~25 % diameter decrease yields ~80 % length increase — use volume-preserving
squash-stretch on a capsule, not naive uniform scale [80].

**IK caution.** Full multi-objective IK (gradient descent balancing reach + rotation + torsion +
a "comfort function" for organic curl) exists and produces believable coiling [70][71], but a
*naive* IK chain is reported to clip and look unnatural at the body attachment; a blend of a few
additive poses by target angle was more robust in one shipped case [68]. For a squid with many
arms, **limit full simulation to 1–2 active grapple arms** and drive the rest with cheap analytic/
sine motion — soft bodies "devour the CPU/GPU if used excessively" [95][302-in-report].
Verlet chains are production-proven (UE5 cables, Hitman ragdolls; ~0.5–0.8 ms for 200 nodes with
Burst) so a handful of joints × a few arms is well within budget [95][67].

*Confidence: high on the Verlet-chain + phase-shifted-sine techniques (cross-source) and on the
biomechanics (three peer-reviewed sources agree on the 20–40 ms/>2 m/s/~250 m/s² figures). Medium
on IK specifics (single sources).*

## 3. Swallow / ingest-and-disappear

Standardly built from **two stacked halves: a "pull-in/warp" and a "disappear/dissolve."**

**Pull-in (vacuum toward the mouth point):**
- **Radial UV contraction:** `new_r = dist_from_center + breath; uv *= new_r/dist_from_center`,
  drive `breath` negative over time (~−0.3..0.3 range) to pull the silhouette toward the point
  rather than uniformly shrinking [33].
- **Pinch:** translate sample coords toward the pinch point with smoothstep distance falloff —
  explicitly called an ingestion primitive [73].
- **Inflate with negative strength** = controlled shrinkage toward center [73].
- **Twirl / polar twist** gated inside a radius adds a "spiral down the gullet" read; keep it
  local so the whale body stays undistorted [33][73].
- **Domain warp** `f(p + h(p))` with `h` from fBm makes the pull organic (warp toward throat)
  rather than a clean shrink; nesting warps stages multi-phase absorption [45].
- All of pinch/inflate/twirl share one methodology (offset a sampling circle by position/range/
  strength/time) so you can sequence them from **one shared progress uniform** in one pass [73].

**Disappear (dissolve):**
- Sample noise, compare to an animated threshold, **`clip`/`discard`** (or a branch test) below it;
  animate the cutoff 0→1 [97][10][75][17]. Passing a negative to `clip` fully removes the pixel
  (truly "gone", not just transparent) [97].
- **Direct the disappearance order:** subtract the animated amount from a **spatial gradient**
  (e.g. distance-to-mouth, or a body-axis gradient) instead of pure noise, so the squid recedes
  head-first/into-the-jaw — white regions of the mask dissolve first [97][35][50][75].
- **Glowing dissolve edge:** subtract two offset step evaluations (edge width ~0.05) to isolate a
  thin band, tint it (bioluminescent/digestive glow) [75][10][17]. Reuse the "isVisible→0 near
  threshold" value to drive a rim glow — reads as a last flicker of life at the vanishing edge [97].
- **Multiply the mask by ~0.999** so pure-white pixels can still cross the threshold — else
  remnants never disappear [97].
- Fudge: noise-distort the dissolve edge (noise strength ~0.25) to avoid an artificial straight
  cut [17].

**Timing / juice for the swallow:**
- **Pace it slower than the strike/opening that preceded it** [82].
- Sequence: hit-stop at contact → brief slow-mo during ingestion → lingering after-effect (ink/
  bubble/ripple) for a few seconds after the squid is gone (don't cut instantly) [9][66][60].
- Optional peristaltic "gulp" — modulate `breath`/twist with a slow sine for a throb rather than a
  monotonic contraction [33].
- Reuse assets by **reversing direction**: outward attack particles flipped to flow inward = the
  swallow beat [82][176-in-report].
- In games, ingestion pays off mechanically (Maneater: eating heals) — reinforces the predator
  fantasy [99].

**Caveats (verified):** the dissolve/vortex sources are Godot/Unity ShaderLab/HLSL — the *math*
(radial/pinch/twirl remap, domain warp, noise-threshold clip, directional dissolve) ports to GLSL,
but built-in names (`clip` vs `discard`, `TIME`, `_Amount`) do not [30][33][97]. Several sources
assume a UV-mapped mesh/sprite; in a pure procedural-SDF context you drive the same math from the
distance field directly [303-in-report].

*Confidence: high on the technique inventory (pinch/inflate/twirl/radial + noise-threshold
directional dissolve, multiple independent sources). Medium on exact parameter values (single-
source, engine-specific).*

## 4. Compositing two creatures without seams (smooth-min)

- **The mechanism is smooth-min.** Combine per-creature/per-part SDFs with `smin` instead of `min`
  so predator+prey geometry blends into one continuous surface at contact [98][32][31][206-in-
  report]. `k` (radius of influence) = how fused they look; small `k` keeps shapes distinct until
  near-contact, large `k` fuses early — animate `k` up as the jaw clamps [98][32].
- **Variants** (all trace to Iñigo Quílez [256-in-report]): **polynomial** (fastest, easiest to
  control, minor 2nd-derivative kink — fine for a fast bite) [32]; **exponential** `−log2(exp2(−ka)
  +exp2(−kb))/k`, **order-independent** (blend result doesn't depend on operand order — good when
  looping over many tentacle/jaw segments) [20]; **pow**. Mix per use: polynomial for cheap
  secondary segments, exp+color-weight for the primary jaw/prey contact [32][20][256-in-report].
- **`vec2` smin returns a blend weight** — feed its second component to `lerp(colorA,colorB,w)` so
  the *colors* fuse exactly where the geometry fuses (no "geometry merges but textures clip" seam)
  [20].
- **Seam pitfalls (verified, load-bearing):**
  - **Do NOT vary the blend parameter discretely by nearest-surface/body-part ID — it reintroduces
    discontinuities (exactly the seam smooth-min is meant to remove).** Vary it as a smooth
    function of position/time [36].
  - Smooth-min is **not idempotent** — `smin(a,a) = a − r·log2` — so **overlapping regions double-
    count and bulge/sink** the surface. Fine for a single jaw+prey contact; if you stack many
    overlapping tentacle segments on one prey patch, apply the **negative-weight correction**
    `−r·log(Σe^(−aᵢ/r) − Σe^(−bⱼ/r))` [98].
  - A seam is also a *shading* bug: normals from auto-diff of the blended field are only correct
    where the blend is truly smooth; a 1st-derivative discontinuity **creases the lighting** at the
    same spot, making it worse than geometry alone [36][180-in-report].
  - CSG trees can be algebraically restructured via `min(max(a,b),c)=max(min(a,c),min(b,c))` to
    remove discontinuities while preserving the boolean result [36].
- **Cost caveat:** exponential smin has poor spatial locality (must evaluate every shape within
  ~5r) and the `exp` is expensive — a large dramatic `k` widens the region that must be evaluated
  per pixel [98]. `glsl-combine-smooth` (Korndörfer/NVScene) gives an explicit radius param and
  claims not to distort the field, a candidate to avoid the overlap bulge cheaply [31][205-in-
  report]. `glsl-smooth-min` is MIT-licensed — copyable straight into a production GLSL shader [32].

*Confidence: high. This is the best-covered facet: the mechanism, the variants, and all three
pitfalls (ID-switching, non-idempotence, normal breakage) are each multi-source and were among the
verified findings.*

## 5. Juice / game-feel for the impact moment

**Hit-stop is the centerpiece.** Freeze attacker + victim at the instant of contact [15][74].
Purpose: gives the eye frames to register the hit, and implies enormous force (a limb stopped mid-
motion "must have hit something hard") [15]. In single-player it's purely aesthetic — tune for
feel, not frame-data [15]. An academic study of 16 action games found titles *lacking* hit-stop
were rated dull/powerless (<70 % impact-feel satisfaction); Dark Souls 2 is the cautionary
"weightless" example [9][15].
- **Durations (concrete):** ~0.2 s / ~12 frames as a starting point [53]; beat-'em-up corpus 2–11
  frames (Final Fight 6, Captain Commando 8, Punisher 6–11) [63]; scale with weight — Guilty Gear
  ~7 light /10 heavy, DBFZ up to **1 s** for finishers [9]. → short (~2–6 fr) tentacle lash, longer
  (~8–11 fr) jaw-clamp, big (~0.5–1 s) swallow finisher.
- **Freeze only attacker+victim, keep the rest of the scene running** (Capcom pattern) — a global
  freeze reads as lag [100][63]. Keep particles + camera moving during the freeze so it isn't
  jarring [69][153-in-report].
- **Implementation here:** hold the animation-time uniform that drives the jaw/tentacle SDF for N
  frames, then resume (the shader analogue of setting time-dilation to 0) [81][53].
- Add small **object-level jitter** during the freeze (Final Fight "sprite shake": damaged sprite
  jitters L/R) — a per-object UV/vertex jitter, distinct from camera shake [63][53][101].
- Hit-stun (a victim-only "caught/recoil" state) is distinct from hit-stop and can be a single-
  frame pose — cheap [79-report][99]. It justifies chaining the swallow (prey can't counter while
  grappled) [53-report/79].

**Screen shake — trauma model.** Maintain `trauma∈[0,1]`, add on impact (light +0.2, heavy +0.5),
decay linearly; **shake = trauma² or trauma³** so only strong hits shake hard (trauma 0.3/0.6/0.9 →
3/22/73 % shake at squared) [4][7]. **Sample offsets/angles from Perlin noise, not per-frame
random** — Perlin stays coherent under hit-stop (time stops, value holds) and slow-mo (interpolates)
so shake + freeze coexist cleanly [4][7]. In **2D, combine translational + rotational** ("T+R =
awesome"; rotation-only is "lame" in 2D) [4]. **Make it tunable/disable-able — camera shake is a
documented motion-sickness trigger** (Halo Infinite exposes 0–100 % sliders for shake/blur/speed-
lines; Xbox/Apple accessibility guidance says avoid or provide an off toggle) [51][19].
*(Project note: AR-Sandbox's "camera" is a fixed projector — a literal screen shake would jog the
whole projected image over physical sand. Treat as optional/subtle; the shader already has a
`waveBurst`/sonar-ping shock the fight can trigger instead — see handoff.)*

**Squash-and-stretch.** The only sourced implementation is a 3D vertex shader (Godot) — not
directly a 2D-SDF technique; the *ratio math* (deform along one axis, inverse on the perpendicular)
is a conceptual analog you'd reimplement as SDF coordinate warping [34]. Parameterization pattern:
intensity knob + direction vec2 + offset [34]. Volume-conserving stretch is biologically correct
for the tentacle (see §2) [80]. One study: abrupt non-interpolated pose snaps can read as *more*
impactful than smooth squash tweens — a hard jaw-snap is legitimate [9].

**Layering ("juice" = amplified feedback).** No single technique suffices — impact feel emerges
from **simultaneous redundant channels**: freeze + shake + flash/bloom + particles + sound
[9][4][151-in-report]. "Cascading action" — stagger sub-effects over time (jaw impact → water/ink
puff → tentacle-tighten → struggle particles → swallow gulp/vanish) reads as an escalating chain,
not one burst [74]. **Escalate the juice curve** — light telegraph feedback, heavier on the
grapple/bite, heaviest (freeze+shake+lingering particles) on the ingestion climax [9-report/163].
**Reserve the big stack for the rare kill; lighter effects for near-misses** [81][101]. **Every
flourish must echo the mechanic** [81][100]. **Effect permanence** — lingering ink/smoke after the
swallow extends the feedback past the instant [66][60]. **Pair every visual beat with a sound**
(impact thud / wet grapple / gulp; vary cues to avoid fatigue) [81][23][196-in-report].
**Ease, don't lerp** — linear reads flat; ease-in snap for the bite, overshoot-settle for wrap/
recoil (follow-through), slow-in/out for weight [81][89][148-in-report]. **Silence/negative space
before the strike** makes the burst land [101]. **Over-juicing is real** — excess particles cost
performance and habituate the player; vary/escalate on repeats [101][100].

**Frameworks (for structuring the whole thing).** Swink's Game Feel = real-time response +
simulated space + polish, all three needed [52][23]. Disney principles that matter most here:
Anticipation (telegraph), Staging (readable approach), Follow-through/Overlapping (jaw recoil,
tentacle settle), Timing (weight), Exaggeration (push poses beyond realism) [74][89]. Polish = last
10–20 % of effort; its absence is strongly felt even when unnoticed when present [74].

*Confidence: high — this facet had the most sources and strong cross-source agreement; hit-stop and
the trauma/Perlin shake model were verified.*

## 6. Real-world biology as design fuel

**Sperm whale (the predator):**
- Head ≈ ⅓ of body length; loudest animal vocalisation on Earth → oversized-head silhouette +
  dominant low click/boom audio [78].
- **Only the lower jaw is functional** (narrow, 20–26 large teeth/side, white band near the teeth);
  upper teeth vestigial/rarely erupt → **animate one SDF jaw against a static upper**, halving the
  moving geometry; the white band is a built-in telegraph you can brighten pre-bite [79].
- Hunts squid on deep dives — routine 2,000 ft / 45 min, extreme >2 km / 90 min; ~17 prey-capture
  attempts per dive; surfaces to recover several minutes → a **committed dive/hunt phase + forced
  surface-recovery cooldown** (natural pacing, not an arbitrary timer) [78][79][13].
- **Depredation** = uses jaw tension + violent shake to strip prey off longlines — a distinct
  thrash/shake attack variant reusing the same jaw rig [79]. (Believed socially learned → per-
  instance "learned technique" variety, but explicitly a hypothesis [79].)
- Varied diet (squid, sharks, skates, fish), ~3–3.5 % body weight/day → target-priority list +
  an appetite/pursuit-intensity variable [79].

**Squid/cephalopod (the prey):**
- Arms are **muscular hydrostats** (no skeleton) moving via four primitives — bend, elongate,
  torsion, stiffen — from orthogonal muscle layers → treat wrap/grip and reach/strike as distinct
  animation channels [80][1].
- Predation sequence: **orient → slow approach to ~1 mantle length (the telegraph window) → fast
  committed lunge (~½ mantle) + tentacle strike → suckers latch → stalk shortens to reel in → 8
  arms subdue/manipulate for ingestion** — a ready-made state machine with limb hand-off
  [49][80][109]. Post-capture arms form three pseudo-joints with counter-propagating muscle waves
  [80].
- Tentacle vs arm are physically different systems (tentacle: fast, low-force javelin; arm: slow,
  high-force grip) → two distinct attacks on one creature [80][127-in-report][189-in-report].
- Directional wrap via helical (L/R-handed) muscle → compute wrap-twist direction from prey angle
  [80].
- **Speculative flavor (source self-flags as unproven):** giant squid retreating to depth to
  evade whales; squid bolder when whale pressure is low → a "flee to sanctuary depth" prey state +
  predator "escalate pursuit"; boldness inversely tracks predator presence [13]. Use as flavor,
  not cited biology.

*Confidence: high on anatomy/kinematics/timing (NOAA + 3 peer-reviewed JEB/Frontiers/PubMed
sources, mutually consistent); the co-evolution/boldness ideas are explicitly speculative in-source
and labelled as such.*

## 7. Compositing multiple SDF creatures in one fragment shader (practical)

- **Domain repetition** redraws one authored creature as many (background fish/krill, or repeated
  tentacles), offsetting animation phase per cell-id so they don't look identical — the core cheap
  multi-instance trick [42][44].
- **Bilateral symmetry fold** (`p.x=abs(p.x)`) before evaluating halves/quarters primitive cost
  for symmetric parts (jaw halves, tentacle pairs) [42][37].
- **Per-creature SDF → smooth-min blend at contact** is the compositing architecture (see §4)
  [206-in-report][31].
- **Invertible deformation** lets a deforming creature keep stable texture mapping without a pre-
  deformed copy/extra pass [42].
- **The distance field is already computed per pixel — reuse it for free** to drive proximity
  effects (wet sheen, dissolve erosion, AA) without a second pass [43].

*Confidence: high (mostly Quílez primary sources).*

## 8. Performance / real-time on modest / integrated GPUs

You are **fragment-bound** — simplify shader math/texture use first [22][139-in-report].
- **Bounding-volume early-exit** is the single highest-value technique: skip a creature's SDF
  subtree if the current closest distance already beats its bounding sphere [43]. **Reuse shapes
  already in the model as their own bounds** (measured **8× speedup**); don't author separate
  bounding geometry [43].
- **Primitive budget:** whole creatures fit in **~32 primitives**; keep the union/smin tree small
  [42]. Exploit symmetry to cut evaluations [42].
- **Branching is expensive on integrated/WebGL/mobile GPUs** — avoid deep per-part hierarchical
  traversal and per-shape-type branches (warp divergence) [43][116].
- **Raymarching is much costlier than rasterization** (unoptimized demoscene shaders do 100–1000
  SDF evals/pixel); hierarchical/coarse-to-fine sampling can cut that ~1000× (to ~0.1/pixel), but
  works best in scenes with lots of empty space — **the opposite of a screen-filling bite climax**,
  so treat those speedups as best-case [18][58][138-in-report]. *(For AR-Sandbox this is largely
  moot — it's 2D SDF shapes composited over the water surface, not a full raymarch — see handoff.)*
- **Coarse-then-fine / cone-marching in 8×8 patches**, and interpolated shading over 10×10 patches,
  roughly double frame rate; 8×8 tiles suit 2D cache locality across vendors [58][22][231-in-
  report].
- **Dissolve/transparency is extra cost** — minimise blended layers, draw last; prefer a
  **precomputed noise texture** over procedural noise on weak GPUs; consider a **branch-test
  dissolve instead of `discard`** (`discard` disables early-Z on many GPUs); double-sided (`Cull
  Off`) dissolve ~doubles fragment work [75][85][17][35]. (On tile-based mobile GPUs blending is
  cheaper — architecture-specific [22].)
- **Lower render resolution** is the single most portable perf lever [18]. Reduced precision
  (`mediump`/`lowp`) saves bandwidth (Arm-specific) [22]. VRS/compact FP formats help if you use
  aux buffers [22].
- **2D SDF shapes** batch well (~144 B/vertex, fewer draw calls) but watch warp divergence;
  tightly-bound quads cut overdraw [60].
- **AI is not the bottleneck** — behavior state memory is tiny (~25 KB for 100 creatures in Halo 2)
  vs the shader cost; AI must tick ≥30 Hz and shares the frame budget with the shader [91][120].

*Confidence: high on the qualitative techniques (bounding early-exit, primitive budget, branch
cost, resolution lever). The dramatic hierarchical-speedup numbers are CPU-measured and best-case;
several sources self-flag the lack of integrated-GPU benchmarks.*

## 9. Games / talks / demos that did creature bite-grapple-swallow

- **BELOW — "A Dark Mind: The AI of The Dark"** (Robin Vierich, Capy, GDC 2019): giant kinematic
  limbs, multi-tentacle coordination, behaviorally cohesive combat — the best-matching named talk.
  Only session-header topics were retrievable, not the technical content — **worth watching for
  ChatGPT-5.5/you to mine directly** [26].
- **Maneater** (shark predator): **soft-focus targeting (hold focus to lock before bite) gates the
  instakill behind an aim skill-check**; eating prey heals (ingestion = resource loop); enemies
  **glow gold** to telegraph strong attacks; **grapple = leap-grab-drag underwater** repositions
  the fight; tail variants add ranged openers; tailwhip stuns / launches enemies as projectiles
  [99].
- **Zelda-VFX-in-Unity breakdown:** portal/vortex ingestion = **scroll texture inward toward
  center** (invert the outward explosion scroll); dual-sampler flow-map twirl; **swallow paced
  slower than opening**; reuse outward FX reversed for ingestion [82].
- **Sea of Thieves kraken/megalodon** and **Chris Hecker's Spore liner notes** were fetched but
  yielded no usable extracted facts — flagged as gaps to read directly [85][14].

*Confidence: medium — the Maneater/Zelda-VFX design lessons are single-source (practitioner
guides); the BELOW talk content wasn't extracted.*

---

## Contested / corrected / refuted claims

Of 107 completed verification verdicts: **64 confirmed, 38 corrected, 3 refuted, 2 unverifiable.**
The verification stage did not finish (spend/agent-cap kill), so not every finding above was
independently re-checked. The corrections were overwhelmingly *scoping refinements* rather than
reversals, e.g.:
- Many "SDF tentacle/jaw" tutorials are **vertex-displacement on a mesh (Unity/Godot/HLSL), not a
  pure single-pass 2D-SDF fragment shader** — corrected repeatedly (cyanilux tentacle needs ~700-
  vert mesh; alanzucconi is skinned-mesh + per-bone scripts; squash-stretch is a 3D vertex shader)
  [76][70][34]. The *math* ports; the *pipeline* claim was narrowed.
- Dissolve/vortex code is engine-specific (`clip`/`_Amount`/`TIME`); only the underlying math is
  portable to raw GLSL [30][33][97].
- The "hierarchical SDF gives 1000× speedup" figures are **CPU-measured and best-case for empty
  scenes**, not guaranteed for a dense bite climax [18][58].
- Whale dive figures differ by source (2,000 ft/45 min routine vs >2 km/90 min max) — don't treat
  either as a hard ceiling [79][13].
- The squid↔whale co-evolution / prey-boldness ideas are **self-flagged speculation** [13].

No finding used in the "Answer first" section was refuted. The 3 refuted / 2 unverifiable verdicts
landed on peripheral single-source claims not load-bearing for implementation.

---

## Gaps (honest) + coverage statement

**Coverage vs. the 8 success criteria:**

| Criterion | Covered? | Strength |
|---|---|---|
| 1. Jaw-close bite SDF technique | ✅ Yes | High (§1) |
| 2. Tentacle wrap/lash/grapple technique | ✅ Yes | High (§2) |
| 3. Swallow/ingest-and-disappear technique | ✅ Yes | High (§3) |
| 4. Juice/game-feel for impact | ✅ Yes | High (§5) |
| 5. AI/behavior depth (telegraph/FSM/escape) | ✅ Yes | High (§ Answer 7–9; sources [2][3][83][84][86][56][12][91][24]) |
| 6. Real-world whale/squid biology | ✅ Yes | High (§6) |
| 7. Multi-SDF compositing without seams | ✅ Yes | High (§4, §7) |
| 8. Performance on modest GPUs | ✅ Yes | High–Medium (§8; qualitative solid, integrated-GPU benchmarks missing) |

**All 8 criteria are satisfied.** Genuine gaps:
- **No single canonical "here's the whole bite-grapple-swallow fragment shader" example exists** —
  the answer is assembled from primitives. Expected, and fine: this repo already has the creature
  SDFs to build on.
- **The one best-matching game talk (BELOW) was not content-extracted** — only its topic headers.
  Recommend watching it directly [26].
- **Integrated-GPU (Intel UHD-class) SDF benchmarks are absent** — perf guidance is qualitative +
  discrete-GPU/CPU/mobile-measured. Mitigated because AR-Sandbox composites *2D* SDF shapes over an
  existing surface, not a full raymarch (the expensive case the perf literature worries about).
- **Verification/gap-loop rounds 2–3 did not run** (killed) — so this is a strong first-pass survey,
  not an exhaustively adversarially-verified one. Load-bearing implementation claims are cross-
  source; treat the finer design/juice recommendations as well-sourced consensus.
- **No AR-projection-specific literature** (fixed-projector "camera", no per-player viewport,
  colormap-over-sand constraints) — handled in the handoff by reinterpreting camera-shake/lock-on
  ideas for this medium.

---

## Sources (101; all resolve — `*` = live page that returns a bot-protection code to `curl` but
was fetched successfully by a research agent)

1 http://labs.bio.unc.edu/Kier/research.html · 2 http://www.chaoticstupid.com/telegraphs-2-post-attack-vulnerability/ · 3 http://www.gameaipro.com/GameAIPro3/GameAIPro3_Chapter12_A_Reusable_Light-Weight_Finite-State_Machine.pdf · 4 http://www.mathforgameprogrammers.com/gdc2016/GDC2016_Eiserloh_Squirrel_JuicingYourCameras.pdf · 5 https://80.lv/articles/how-to-create-dynamic-tentacle-and-rope-simulation-inspired-by-returnal · 6 https://agatedragon.blog/2024/04/21/shadertoy-rotated-rectangle-transition/ · 7 https://archive.org/stream/GDC2016Eiserloh/GDC2016-Eiserloh_djvu.txt · 8 https://arxiv.org/abs/2011.09201 · 9 https://arxiv.org/pdf/2208.06155 · 10 https://blog.febucci.com/2018/09/dissolve-shader/ · 11 https://blog.littlepolygon.com/posts/fsm/ · 12 https://book.leveldesignbook.com/process/combat/enemy · 13 https://carnegiemnh.org/sperm-whales-and-giant-squid/ · 14 https://chrishecker.com/My_Liner_Notes_for_Spore · 15 https://critpoints.net/2017/05/17/hitstophitfreezehitlaghitpausehitshit/ · 16 https://danielchasehooper.com/posts/code-animated-rick/ · 17 https://danielilett.com/2020-04-15-tut5-4-urp-dissolve/ · 18 https://dercuano.github.io/notes/sdf-notes.html · 19 https://developer.apple.com/help/app-store-connect/manage-app-accessibility/reduced-motion-evaluation-criteria/ · 20 https://discussions.unity.com/t/order-independent-smooth-min-for-calculating-color-blending-factor/851395 · 21 https://discussions.unity.com/threads/tail-animator-procedural-tail-animation-for-tentacles-simple-capes-squids-and-more.541064/ · 22 https://documentation-service.arm.com/static/67a62b17091bfc3e0a947695?token= · 23 https://en.wikipedia.org/wiki/Game_feel · 24 https://gameprogrammingpatterns.com/state.html · 25 https://gdcvault.com/play/1020861/Don-t-Juice-It-or · 26 https://gdcvault.com/play/1026451/A-Dark-Mind-The-AI · 27 https://github.com/MiniMax-AI/skills/blob/main/skills/shader-dev/techniques/sdf-3d.md · 28 https://github.com/OctoClo/OctopusProject · 29 https://github.com/ashima/webgl-noise · 30 https://github.com/den4ic/ShaderMorph · 31 https://github.com/glslify/glsl-combine-smooth · 32 https://github.com/glslify/glsl-smooth-min/blob/master/README.md · 33* https://godotshaders.com/shader/2d-swirling-vortex-portal/ · 34* https://godotshaders.com/shader/squash-and-stretch/ · 35 https://halisavakis.com/my-take-on-shaders-dissolve-shader/ · 36 https://incoherency.co.uk/blog/stories/frep-cad-building-blocks.html · 37 https://inspirnathan.com/posts/51-shadertoy-tutorial-part-5/ · 38 https://inspirnathan.com/posts/60-shadertoy-tutorial-part-14/ · 39 https://iquilezles.org/articles/distfunctions/ · 40 https://iquilezles.org/articles/distfunctions2d/ · 41 https://iquilezles.org/articles/distgradfunctions2d/ · 42 https://iquilezles.org/articles/raymarchingdf/ · 43 https://iquilezles.org/articles/sdfbounding/ · 44 https://iquilezles.org/articles/sdfrepetition/ · 45 https://iquilezles.org/articles/warp/ · 46 https://jamie-wong.com/2016/07/15/ray-marching-signed-distance-functions/ · 47 https://jonathanwhiting.com/writing/blog/verlet_rope/ · 48* https://journals.biologists.com/jeb/article/211/2/164/17681/Muscle-specialization-in-the-squid-motor-system · 49* https://journals.biologists.com/jeb/article/223/3/jeb218081/223733/Specialization-for-rapid-excitation-in-fast-squid · 50* https://journals.biologists.com/jeb/article/226/Suppl_1/jeb245295/307147/Biomechanics-motor-control-and-dynamic-models-of · 51 https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/117 · 52 https://lizengland.com/blog/review-game-feel-by-steve-swink/ · 53* https://medium.com/@cobracode/hitstop-in-unreal-engine-cbe85a907728 · 54* https://medium.com/@den4icccccc/morphing-geometric-shapes-with-sdf-in-glsl-fragment-shaders-and-visualization-in-jetpack-compose-48fd8d403e24 · 55 https://mini.gmshaders.com/p/gm-shaders-mini-sdf-tricks · 56 https://note.com/darkangels_417/n/nb520b22d60f7?hl=en · 57 https://pointersgonewild.com/2016/05/08/optimizing-ray-marching-through-partial-evaluation/ · 58 https://pointersgonewild.com/2026-03-06-a-recursive-algorithm-to-render-signed-distance-fields/ · 59 https://pubmed.ncbi.nlm.nih.gov/9317299/ · 60 https://randygaul.github.io/graphics/2025/03/04/2D-Rendering-SDF-and-Atlases.html · 61 https://realtimevfx.com/t/help-how-to-achieve-this-kind-of-dissolve/19291 · 62 https://realtimevfx.com/t/shadertoy-goin-strong/4393 · 63 https://shane-sicienski.com/blog/blog-post-title-one-55pmn · 64 https://stegu.github.io/webgl-noise/webdemo/ · 65 https://thebookofshaders.com/07/ · 66 https://theengineeringofconsciousexperience.com/jan-willem-nijman-vlambeer-the-art-of-screenshake/ · 67 https://toqoz.fyi/game-rope.html · 68 https://torchinsky.me/kwad-devlog-5/ · 69 https://www.ahmadmohammadnejad.com/sandbox/a-more-realistic-hitstop · 70 https://www.alanzucconi.com/2017/04/12/tentacles/ · 71 https://www.alanzucconi.com/2017/04/17/procedural-animations/ · 72 https://www.alanzucconi.com/2017/06/20/tentacle-suckers-shader/ · 73 https://www.besthub.dev/articles/shader-based-image-deformation-effects-implementation-and-principles-31399fa7f53c · 74 https://www.cs.cornell.edu/courses/cs4154/2015fa/sessions/lecture14.pdf · 75 https://www.cyanilux.com/tutorials/dissolve-shader-breakdown/ · 76 https://www.cyanilux.com/tutorials/tentacle-shader-breakdown/ · 77 https://www.deviantart.com/augustinasraginskis/journal/Devlog-19-Tentacle-Attack-1204551565 · 78 https://www.fisheries.noaa.gov/science-blog/diving-deep-sperm-whale-clicks · 79 https://www.fisheries.noaa.gov/species/sperm-whale · 80 https://www.frontiersin.org/journals/cell-and-developmental-biology/articles/10.3389/fcell.2016.00010/full · 81 https://www.gameanalytics.com/blog/squeezing-more-juice-out-of-your-game-design · 82 https://www.gamedeveloper.com/art/recreating-the-zelda-vfx-in-unity · 83 https://www.gamedeveloper.com/design/building-the-ai-of-f-e-a-r-with-goal-oriented-action-planning · 84 https://www.gamedeveloper.com/design/enemy-attacks-and-telegraphing · 85 https://www.gamedeveloper.com/design/how-megaladons-krakens-and-skeleton-ships-work-in-sea-of-thieves-part-3-of-4- · 86 https://www.gamedeveloper.com/design/introduction-to-steering-behaviours · 87 https://www.gamedeveloper.com/design/recalling-the-leviathan-axe · 88 https://www.gamedeveloper.com/design/video-indies-resist-the-urge-to-juice-it-or-lose-it- · 89 https://www.gamedeveloper.com/production/the-12-principles-of-animation-in-video-games · 90 https://www.gamedeveloper.com/programming/advanced-character-physics · 91 https://www.gamedeveloper.com/programming/gdc-2005-proceeding-handling-complexity-in-the-i-halo-2-i-ai · 92 https://www.gamedeveloper.com/programming/the-great-disappearing-act-creating-dissolve-vfx-with-unity-surface-shaders · 93 https://www.gdcvault.com/play/1022019/Goal-Oriented-Action-Planning-Ten · 94 https://www.lexaloffle.com/bbs/?tid=154658 · 95 https://www.owlree.blog/posts/simulating-a-rope.html · 96 https://www.ronja-tutorials.com/post/034-2d-sdf-basics/ · 97 https://www.ronja-tutorials.com/post/038-dissolve/ · 98 https://www.smish.dev/math/smin_overlap_correction/ · 99 https://www.thegamer.com/maneater-guide-shark-combat/ · 100 https://www.wayline.io/blog/the-juice-problem-how-exaggerated-feedback-is-harming-game-design · 101 https://www.wayline.io/blog/the-perils-of-over-juicing

*(In-text markers like "[127-in-report]" refer to the numbered finding in the salvaged research
digest, not to this source list; the underlying source URLs for those findings are cited alongside.)*
