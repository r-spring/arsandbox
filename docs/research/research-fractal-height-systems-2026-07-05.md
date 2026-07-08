# Height-reactive pattern overlays for the AR sandbox — ranked buildable shortlist

*Research date 2026-07-05 (report finalized 2026-07-06). Framed strictly as mathematics, graphics, and code.*
*Question: beyond the existing two-scalar-field PDE texture overlay (Gray-Scott parameterization), which real-time pattern-formation / fractal field techniques can run as GPU texture overlays that visibly respond to a continuously changing heightfield?*
*Constraint profile for ranking: legacy GLSL 1.10/1.20 fragment-shader ping-pong, RGBA32F texture rectangles, no compute shaders/SSBOs, ~640×480 grid at 30 fps with 10–60 substeps/frame on an integrated GPU that also runs the shallow-water solver; per-cell inputs: elevation + water depth/flux.*

---

## The answer

Four families are strong builds; four are feasible with real caveats; three fight the fragment-only constraint. Ranked by wow-per-effort under this exact pipeline:

| # | System | Type | Fits pipeline? | Height coupling | Reacts to reshaping? |
|---|--------|------|----------------|-----------------|----------------------|
| 1 | Erosion / channel-network formation | stateful, ~6 passes/step | ✅ direct precedent | intrinsic — consumes elevation + flux | inherently, instantly |
| 2 | Other two-field PDE parameterizations (Brusselator, Gierer–Meinhardt, 3-field cyclic) | stateful ping-pong | ✅ reuses ReactionField as-is | same coefficient-by-elevation scheme already built | same as current overlay |
| 3 | Stateless fractal noise stack (fBm + domain warp + curl fields) | **stateless** | ✅ trivial | pattern is a *function of* the heightfield | instantly, by construction |
| 4 | Spreading-activation lattice w/ refractory states | stateful, 1 channel | ✅ direct precedent | excitability / recovery time by elevation | propagation paths re-route live |
| 5 | Self-organized-criticality lattice (sandpile family) | stateful, 1 channel | ✅ precedent (fixed rule) | threshold-by-elevation = **novel extension, no precedent** | avalanches triggered by terrain deltas |
| 6 | Texture-grid aggregation (cyclic DLA) | stateful ping-pong | ✅ grid-native variant | threshold texture *is* the documented input | accretion zones follow the sand |
| 7 | Branching line-network PDE (Meinhardt 1976 four-field) | stateful ping-pong | ✅ structurally RD | via source/sink coefficient fields | like the current overlay |
| 8 | Laplacian-growth branching / anisotropic phase-field | stateful | ⚠️ precedent unreachable | anisotropy orientation from elevation gradient | regrowth after wipe |
| 9 | Ulam–Warburton lattice | stateful, 1 channel | ✅ trivially cheap | band-gating (no precedent) | gate moves with terrain |
| 10 | Trail-field transport networks | agent-based canonically | ⚠️ fragment-only unproven; PDE reformulation may rescue | deposition/sensing cost by slope | trails re-route around new terrain |
| 11 | Wide-kernel convolution automata (SmoothLife / Lenia) | stateful, wide kernel | ❌ 361–1,849 taps/px/**substep** | possible via multi-channel variant | n/a — cost disqualifies first |

Not viable as texture fields at all: formal-grammar branching / space-colonization (explicit node lists and spatial queries, not local texture updates — see §Tier 3).

---

## Tier 1 — build these

### 1. Erosion and channel-network formation  *(confidence: high)*

The most literally height-reactive family — the pattern *is* terrain change. Small perturbations in initial terrain amplify into branching channel networks; coupling a slow dissolution regime with a fast force-based regime is specifically what produces emergent, unprogrammed channel networks [5][6].

- **Precedent quality is the best of any candidate.** Stava et al. 2008 runs interactive terrain sculpting + hydraulic erosion in shaders with a virtual-pipe flow model: per-cell exchange with 4 neighbors driven purely by height differences — a strictly local texture operation [4]. A WebGL re-implementation documents the pass structure: a full hydraulic step ≈ 6 sequential fragment passes, with a cheap single-pass semi-Lagrangian sediment-advection option vs a costlier 3-pass MacCormack [5]. Thermal relaxation (talus-angle slippage) is a single purely-local pass and the lowest-cost entry point [5][6]. There is even lineage-adjacent precedent: an erosion overlay fork on this same sandbox codebase family [1] and a depth-camera-driven sandbox erosion demo running end-to-end at sub-second response [2].
- **Hard constraint confirmed:** 32-bit float state is *required* — 16-bit produces serious flow errors [4]. Our RGBA32F rectangles satisfy this.
- **Pipeline fit:** architecturally identical to the existing water solver (height-difference pipe flow ≈ the shallow-water flux we already compute). Two integration options: (a) render-only — darken incised paths, tint deposition fans, keep the real heightfield untouched; (b) write carved deltas into a virtual offset layer — the exact mechanism the sand-sculpting feature already added (its per-pixel depth-offset layer), so every downstream consumer sees carved channels.
- **What to avoid:** the stream-power formulation E = K·A^m·S^n needs a drainage-area accumulation field built by iterative global propagation — a poor fragment fit; the virtual-pipe local model gives the same visual class without it [3][5].
- **Reaction to reshaping:** immediate and causal — new slopes redirect flow, incision follows. This is the only candidate where the *user's dig* and the *pattern's response* share physics.

### 2. Additional two-field PDE parameterizations  *(confidence: high)*

Cheapest engineering on the list: keep `ReactionField` byte-for-byte and swap the update rule; the coefficient-by-elevation interpolation and disturbance-reseed already built carry over unchanged.

- **Brusselator:** has an explicit Turing-threshold analysis, and crucially two regimes — stationary spots/stripes *and* an oscillatory wave regime — i.e., patterns that *move* where Gray-Scott's sit still [7].
- **Gierer–Meinhardt with saturation:** stripe↔spot morphology transitions governed by a single parameter — ideal for an elevation-interpolated knob (spots low → stripes high, transitioning live as sand moves) [8].
- **Three-field cyclic competition:** rotating spiral waves even with equal diffusion constants — pack the third field in the spare blue channel [8].
- **Advection coupling:** feeding a flow term into the PDE produces traveling patterns; we already have hu/hv flux per cell to drive it [8]. External-field seeding of patterns is an established artistic technique [9].
- Design rule from the classic texture-synthesis literature: the faster-diffusing field must act as the inhibitor; a "freeze, then re-run at a different scale" cascade yields multi-scale composite patterns [10 — access-gated].

### 3. Stateless fractal noise stack  *(confidence: high)*

Zero state, zero ping-pong, zero stability analysis — the overlay is re-derived from the live heightfield every frame, so response to reshaping is instantaneous by construction.

- **fBm** (octave-summed value/gradient noise) with elevation-driven amplitude/gain, **domain warping** f(p + h(p)·warp) where warp strength follows elevation or slope [11], and **curl fields**: divergence-free flow derived from a noise potential, with a *documented* modulation mechanism — multiply the field by a ramp of an external scalar (used for boundaries in the original paper; substitute the elevation band) [12]. Octave superposition with per-octave ramping localizes detail by height [12].
- Pure-computation GLSL noise (permutation-polynomial hashing) exists as portable legacy-compatible code [13]; the wake shader already compiles a snoise library, so much of this is wired.
- Best used as the ambient "idle shimmer" layer (this is essentially the open "Aurora Terrain" idea from the July-2 menu) — and it composes under any of the stateful overlays.

### 4. Spreading-activation lattice with refractory states  *(confidence: high)*

Traveling excitation fronts and spiral waves (Greenberg–Hastings class) from a 3-state local rule: quiescent → active → refractory → quiescent.

- **Precedent:** a WebGL implementation packs the entire state into one RGBA texture ping-pong, with strictly local (self + adjacent) stochastic rules driven by an externally supplied noise texture [14] — exactly our architecture.
- **Height coupling:** activation probability, refractory duration, or re-activation rate per elevation band; water depth as a propagation barrier. Fronts visibly re-route the moment a ridge is dug through — a direct, legible cause-effect for spectators.
- **Cost:** ~5 taps/px, 1–4 substeps/frame. The cheapest stateful candidate.

---

## Tier 2 — feasible with real caveats

### 5. Self-organized-criticality lattice (sandpile family)  *(confidence: high on facts, medium on visual fit)*

- **Precedent (verified against raw shader source):** a WebGL1 ping-pong implementation with the canonical rule — topple at ≥4 units, redistribute 1 to each orthogonal neighbor — as literal constants [15]; an independent GLSL implementation varies the threshold only by lattice out-degree (walls), never by a sampled terrain field [16]. **A terrain-modulated toppling threshold has no citable precedent — it would be a novel extension** (verified absence, both sources + independent cross-checks) [15][16].
- **Height coupling (proposed, unprecedented):** threshold or injection rate sampled from elevation; inject units where the bathymetry delta is large, so digging triggers avalanche cascades.
- **Caveats:** avalanche relaxation can demand iteration counts far beyond a 10–60 substep budget [17]; at criticality, avalanche shape is decorrelated from the triggering perturbation — the response may read as generic noise rather than *caused by* the dig [17]; the celebrated self-similar identity configurations require extreme iteration counts to converge [17].

### 6. Texture-grid aggregation (cyclic DLA)  *(confidence: medium-high)*

- Classic particle-walk aggregation is a poor fragment fit — the GPU precedents are compute-shader/SSBO based [17] and exact parallel prediction is theoretically hard [17]. The **cyclic texture-grid variant (CDLA)** removes the particles: aggregation state lives in a grid texture, and — the key fact — **the aggregation threshold Tₐ is itself stored in a 2D texture**, an explicitly documented spatially-varying input; a second "limitation threshold" blocks accretion entirely in marked regions [18]. Substitute elevation for both and the height coupling is the documented mechanism, not an invention.
- An evolving noise displacement field varies branch morphology [18]; reported real-time operation at grid scales comparable to 640×480 [18]. The decay parameter gives it excitable-media-like re-cycling so the structure keeps moving [18].
- Needs per-pixel hash RNG — already available in the shader library.

### 7. Branching line-network PDE (Meinhardt 1976 four-field)  *(confidence: medium)*

A four-component PDE system produces branching, loop-forming line networks — structurally the same class as the existing overlay, just with four channels (one RGBA texture, zero new architecture) [19]. Height coupling via the same coefficient-interpolation scheme. The visual is distinct from every other candidate: thin connected filament networks rather than blobs/stripes. Caveat: no GPU port precedent was found; parameter tuning burden is unknown.

### 8. Laplacian-growth branching / anisotropic phase-field  *(confidence: low-medium — key citations unreachable)*

- Lattice Laplacian-growth (dielectric-breakdown-model class) gives lightning-like branching; the fast published algorithm is not fragment-only [20]. Phase-field solidification *does* have a reported fragment-shader GPU precedent at interactive rates on 2003-era hardware, with anisotropy as a cheap closed-form per-cell orientation term — but both supporting pages were unreachable at publication time (flagged in Sources) [21][22]. Full physical accuracy is decisively out of budget; a stylized coarse variant is the plausible target [22].
- Height coupling: orientation/anisotropy from the elevation gradient (branches track contours or fall lines); elevation as the potential field.

### 9. Ulam–Warburton lattice  *(confidence: medium)*

One-channel, trivially cheap CA with bursty self-similar expansion (new-cell counts follow a power-of-2 self-similar sequence) [23]. No height-coupling precedent exists [24] but band-gating the rule is a one-line change. Caveat: rigidly square, lattice-aligned aesthetic — the newest related work deliberately abandons the regular lattice to escape exactly that artifact [24].

---

## Tier 3 — fights the constraint

### 10. Trail-field transport networks  *(confidence: medium)*

The canonical model is per-agent (sense → rotate → move → deposit on a diffusing, decaying trail field) [25], and every high-performance GPU implementation found is compute-shader/SSBO-based [26]; a fixed-function-era fragment pipeline cannot express the per-agent scatter step directly [26]. Three partial rescues, none benchmark-proven at our profile: a plain-WebGL (non-compute) implementation exists [26]; a pheromone-style field precedent exists in the ant-colony-optimization literature as pure texture ops [26]; and — most promising — a 2026 Computer Graphics Forum paper reformulates the trail dynamics as continuous-rate PDEs [27][26], which *is* our architecture. If that reformulation's fields fit an RGBA ping-pong at VGA scale, this promotes to Tier 2; that check is an open item, not a finding.

### 11. Wide-kernel convolution automata (SmoothLife / Lenia)  *(confidence: high — verified from raw shader source)*

The per-substep cost disqualifies it next to the water sim:

- Reference fragment implementations use brute-force O(r²) annulus scans: **1,849 loop iterations/px** at r=21 [28] and **361 taps/px** at r=9 (soft-edged variant; verified line-by-line from the shader) [29]. At 640×480 that is ~1.1×10⁸ taps per *substep* even at the small radius — roughly 10⁹+ per frame at 10 substeps, before the water solver runs.
- **No separable, FFT, or mip/downsampled-kernel fragment precedent exists**: the reference demo's own README names GPU FFT convolution as necessary-but-unimplemented future work [30]; the only demonstrated cost levers are shrinking the radius and loop unrolling [28][29][30]. The r=9 browser precedent reaches "real time" only via 4× spatial downsampling at a throttled 16 fps [29].
- Lenia shares the same convolution+growth-map structure [31]; its multi-channel generalization is the documented route for injecting an external field like elevation [31] — relevant only if a low-substep, quarter-res novelty mode is ever acceptable.

### 12. Formal-grammar branching / space colonization — not a texture field

These require explicit node lists, nearest-neighbor spatial queries, and topology edits — global structure, not local texture updates; the GPU precedent found is a modern compute/HLSL stack [32][33]. The venue that *does* fit our pipeline for the same visual class is candidate 7 (network-formation PDE), or the pattern already proven in this codebase: CPU-side skeleton logic + a fragment SDF overlay (how the existing creature layer works).

---

## Contested claims (verifier corrections applied)

Six claims from the targeted round came back **corrected** (none refuted); the substantive content above incorporates the corrections:

- "Validates the project's **exact** architecture" (sandpile) → overstated: the precedent is WebGL1/GLSL-ES-1.00 with UNSIGNED_BYTE textures at 512², vs our RGBA32F rectangles at 640×480. Precedent-fit caveat, not a factual error [15].
- tsoding's 1,849 figure = loop iterations classified by a squared-distance test, not all landing inside the annulus — the cost characterization stands, the phrasing was tightened [28].
- A tap-count extrapolation's "worst-case" framing was corrected (base numbers confirmed; the headline framing was the verifier's fix) [28][29].
- regl-smooth-life is *not* "the one" fragment implementation (others exist, equally brute-force), and its "archived" status nuance was corrected against the GitHub API [30].
- tmngo repo: no license file; unmaintained since 2021 (as-of 2026-07-05) [29].

**Method honesty:** the first (broad) fleet was stopped mid-verification when the run was re-scoped, so its 155 findings enter this report at analyst confidence with only ~100 of the planned skeptic votes completed (36 confirmed / 18 corrected / 2 refuted / 1 unverifiable among those that ran); corrections that did complete are folded in. The targeted second round (sandpile, convolution automata, trail fields) is fully verified, including raw-source rechecks. Tier rankings lean hardest on the verified material.

## Gaps

- **No precedent anywhere for terrain-modulated SOC/lattice thresholds** — candidates 5 and 9's height couplings are design proposals, not citations (verified absence).
- Phase-field/Laplacian-growth performance claims rest on two pages unreachable at publication (flagged below); treat candidate 8's feasibility as unconfirmed.
- The trail-field PDE reformulation's fragment-shader cost at VGA scale is unmeasured — the promotion path for candidate 10 is untested.
- No integrated-GPU benchmarks exist for most candidates; all cost statements except the convolution-automata tap counts are structural, not measured.
- The dielectric-breakdown model specifically (vs. generic Laplacian growth) surfaced no usable implementation documentation.
- iquilezles.org (fBm/warp canonical articles, fetched during research) was 404 site-wide at publication; claims re-anchored to [11][13].

## Coverage statement

| Success criterion | Status |
|---|---|
| ≥6 ranked candidates w/ look + mechanism + height coupling | ✅ 12 candidates |
| Per-candidate implementability verdict + cited precedent | ✅ for 10; ⚠️ candidate 8 (citations unreachable), candidate 7 (no GPU port found) |
| Reaction to *changing* heights per candidate | ✅ all |
| Stateless / stateful / infeasible classification | ✅ table + tiers |
| Erosion/channel-network family in depth | ✅ Tier 1 #1 |
| Citations to fetched URLs w/ dates | ✅ 30/34 live at publication; 4 flagged |
| Honest gaps | ✅ above |

Prior project research (the 2026-07-01 internal digest) was incorporated rather than re-researched: grid-native aggregation, arrival-time fronts, stochastic fill automata, terrain→parameter mapping formulas, and rendering recipes are documented there; this report adds the implementability verdicts, verified precedents, and cost numbers.

## Sources

*All URLs health-checked 2026-07-06 (HTTP 200 unless noted).*

1. github.com/danigeos/sARndbox — erosion-overlay fork in this sandbox's codebase lineage
2. meetingorganizer.copernicus.org/EGU2020/EGU2020-7069.html — depth-camera sandbox erosion demo (EGU 2020)
3. frozenfractal.com/blog/2025/6/6/around-the-world-23-hydraulic-erosion/ — erosion algorithm survey incl. stream-power + droplet alternatives (2025-06)
4. cs.purdue.edu/cgvlab — Stava et al. 2008, *Interactive Terrain Modeling Using Hydraulic Erosion* (PDF)
5. github.com/LanLou123/Webgl-Erosion (detail.md) — WebGL erosion pass structure
6. makeitshaded.github.io/terrain-erosion/ — thermal + hydraulic erosion write-up
7. visualpde.com/mathematical-biology/brusselator.html — Brusselator regimes (interactive solver)
8. visualpde.com/visual-stories/turing-morphogenesis.html — Gierer–Meinhardt transitions, 3-field spirals, advection coupling
9. visualpde.com/art-pdes/turing-face.html — external-field pattern seeding
10. dl.acm.org/doi/10.1145/127719.122749 — Turk 1991 (⚠️ HTTP 403, access-gated; claims limited to abstract-level facts)
11. thebookofshaders.com/13/ — fBm + domain warping in GLSL
12. cs.ubc.ca/~rbridson/docs/bridson-siggraph2007-curlnoise.pdf — curl-noise; ramp-modulation mechanism
13. github.com/ashima/webgl-noise/wiki — pure-computation GLSL noise, flow-noise variants
14. crawlingrobotfortress.blogspot.com/2020/10/… — spreading-activation automaton, single-RGBA ping-pong WebGL
15. github.com/StrandedKitty/sandpile — WebGL1 SOC lattice (raw source verified)
16. people.reed.edu/~davidp/homepage/students/fish.pdf — Fish 2017, GLSL sandpile thesis
17. (first-fleet findings on SOC iteration counts, aggregation compute-precedents, criticality decorrelation — multiple sources in the fleet harvest, analyst confidence)
18. ciphrd.com/articles/cyclic-diffusion-limited-aggregation-cdla/ — CDLA: threshold-texture input, decay, morphology field
19. algorithmicbotany.org/papers/venation.sig2005.pdf — network-formation models incl. Meinhardt 1976 four-field PDE
20. github.com/ryukau/lightning_rust — Laplacian-growth implementation notes (Kim et al. lineage)
21. masters.donntu.ru/2009/… — phase-field fragment-shader GPU precedent (⚠️ unreachable at publication)
22. jstage.jst.go.jp — ISIJ Intl. phase-field GPU paper (⚠️ unreachable at publication)
23. en.wikipedia.org/wiki/Ulam–Warburton_automaton
24. arxiv.org/abs/2411.03074 — Buxton 2024, lattice-free branching propagation
25. pubmed.ncbi.nlm.nih.gov/20067403/ — Jones 2010, trail-field transport-network model
26. gitlab.cpsc.ucalgary.ca/jeffrey.layton/intrinsic-surface-pattern-generation — implementation survey incl. non-compute WebGL + ACO field precedents
27. giv.cpsc.ucalgary.ca/publication/j85/ — Layton, Samavati & Runions 2026 (CGF), continuous-rate PDE reformulation
28. github.com/tsoding/SmoothLife/blob/master/smoothlife.fs — r=21 annulus shader (raw source verified)
29. github.com/tmngo/smoothlife-shader — r=9 soft-kernel variant (raw source verified; unmaintained since 2021)
30. github.com/rreusser/regl-smooth-life (README) — brute-force convolution; FFT named as unimplemented future work
31. arxiv.org/abs/2005.03742 — Lenia: convolution+growth structure, multi-channel generalization
32. freder.github.io/UnityGraphicsProgrammingBook1 (vol4 ch1) — GPU space-colonization (compute-stack)
33. github.com/mattatz/Dendrite — space-colonization implementation (Unity/HLSL)

*Internal:* the 2026-07-01 project research digest (memory: `ar-sandbox-organic-growth-research`) — prior-art catalog, terrain→parameter formulas, rendering recipes.
