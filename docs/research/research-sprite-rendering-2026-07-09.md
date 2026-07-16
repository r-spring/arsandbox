# Research: Sprite / texture-atlas rendering + flipbook animation for the abyss game

**Date:** research ran 2026-07-09 → 2026-07-12 (synthesis 2026-07-12)
**For:** AR-Sandbox "Into the Deep" `AbyssGame` — adding bitmap creature sprites (whale,
kraken/squid, fish, gull shadows) to the water-surface composite, alongside/replacing the
current pure-procedural SDF creatures.
**Target render surface:** the single GLSL 1.20 full-screen fragment shader
(`share/Shaders/SurfaceAddAbyss.fs`, OpenGL 2.x era, no depth buffer), driven by
per-creature CPU state in `AbyssGame.cpp`, on a fixed projector over physical sand
(integrated/modest GPU).

> **Provenance / confidence note.** Produced by a tiered deep-research workflow (sonnet
> sweep → haiku per-URL extraction → sonnet analysis → 2-vote adversarial verification →
> opus gap critic, 2 rounds). The run was killed and resumed **five times** by machine
> restarts/power loss; the final evidence was reconstructed from the workflow journal:
> **526 unique findings from 388 fetched pages, with 731 completed verification votes
> paired to their claims** (many claims accumulated 4–9 votes across resumes — deeper
> verification than a clean single run would have had). Every citation below traces to a
> URL an agent actually fetched. **Vrui-specific claims carry a special caveat:** agents
> cited stale mirrors (`KeckCAVES/Vrui`, old UC Davis pages, `vrui-vr`) — per project
> policy the canonical Vrui source is <https://github.com/Doc-Ok/Vrui>, so every
> load-bearing Vrui claim was **re-verified against the locally installed Vrui-14.1
> headers** (`/usr/local/include/Vrui-14.1/Images/`), which are the ground truth for what
> our build links. Locally-verified facts are marked **[local]**.

---

## Answer first (the 10 things that matter for implementation)

1. **Stay inside `SurfaceAddAbyss.fs` — do not add a separate textured-quad pass.** The
   architecture literature favors per-object quads once object counts grow (culling,
   batching, coverage-proportional fill cost) [12][15], but the abyss game has a small,
   bounded creature roster and an existing single-pass compositing pipeline with no depth
   buffer; a second blended pass would forfeit in-shader water-tint/dissolve integration
   and add FBO/state machinery. Per-pixel sprite evaluation in the full-screen pass is
   safe **if and only if** it follows three rules: loop to a **compile-time MAX_CREATURES
   constant** (never a uniform bound — uniform-bounded loops defeat unrolling and have a
   documented history of silent misbehavior on old hardware [14]), keep the per-creature
   uniform block small (a 2011-era Intel GMA reports 1024 fragment uniform components ≈
   256 vec4s — dozens of creatures' worth [16]), and early-out per pixel with the
   squared-distance bounding test the shader already uses for SDF creatures — the
   documented failure mode for unbounded per-pixel loops is GPU driver reset [13].

2. **Atlas: one power-of-two `GL_TEXTURE_2D` PNG atlas, normalized UVs, `GL_LINEAR`,
   `GL_CLAMP_TO_EDGE`, NO mipmaps.** Skipping mipmaps sidesteps the entire class of
   mip-level cross-sprite bleeding (bleed baked into coarse mip levels cannot be fixed by
   any UV math [2]) and the implicit-derivative trap (§1c); the projector view is fixed
   scale, so minification is minimal. Prevent residual bilinear bleed at frame borders
   with **2 px gutters + edge-pixel extrusion baked into the atlas** (Aseprite
   `--shape-padding 2 --extrude` [28]) plus a **half-texel UV inset** on each frame rect
   (`0.5/atlasSize` per edge) [5][2]. Wrap modes can't help — they act on the whole
   texture, not per-cell [1][2]. Don't enable anisotropic filtering on the atlas [2].
   `texture2DRect` (the sandbox's existing bathymetry sampler type) is a legitimate
   alternative for NPOT atlases but costs mipmaps, `GL_REPEAT`, and normalized UVs [1];
   POT + `texture2D` is simpler here.

3. **Flipbook math (drop-in GLSL 1.20).** Per creature, CPU uploads a float `phase`
   (frames, monotonically increasing) — same pattern as the existing `animPhase`:
   ```glsl
   float f     = mod(phase + 0.00001, float(FRAMES));   // epsilon: boundary flicker guard
   float i0    = floor(f);
   float i1    = mod(i0 + 1.0, float(FRAMES));          // wrap for looping clips
   float blend = fract(f);                               // crossfade weight
   // frame index -> (col, row); row flipped because sheets are authored top-left-first
   vec2 cell0 = vec2(mod(i0, COLS), (ROWS - 1.0) - floor(i0 / COLS));
   // sample both frames at the inset sub-rect, then: mix(s0, s1, blend)
   ```
   The `floor(mod(...))` wrap with a small epsilon is the standard formula (Unity ships
   exactly this [8]); the **current/next crossfade** (`mix` by `fract`) is the standard
   fix for choppy playback, converged on independently by multiple sources [10][11][9] —
   a 16-frame atlas played over 5 s is only 3.2 fps without it [10]. Crossfade costs one
   extra `texture2D` per creature pixel and lets atlases stay small. The row flip is the
   #1 first-run artifact (UV origin bottom-left vs. sheets authored top-left) [8].
   Note **GLSL 1.20 has no `round()`** — use `floor()` everywhere [2].

4. **Composite with premultiplied alpha, hand-written in the shader.** The fringe/halo
   artifact at sprite edges is a quantified error of straight-alpha blending under any
   linear filtering; it peaks exactly at anti-aliased silhouette edges (worked example:
   255 → 191 darkening) [17]. Use the premultiplied over-operator per layer:
   `color.rgb = sprite.rgb + (1.0 - sprite.a) * color.rgb` — NOT `mix()` on a
   straight-alpha sample [17][23][18]. Premultiply at sample time in-shader
   (`s.rgb *= s.a`) so the stored atlas stays ordinary PNG [19], **and** flood-fill/dilate
   RGB under transparent texels at atlas-export time (Carmack's rule: colors stay
   consistent to the edge even where alpha = 0) — many PNG exporters silently flatten
   transparent-pixel RGB to white/black, which reintroduces fringes [18].

5. **Occlusion = painter's algorithm, back-to-front, in one shader.** With no depth
   buffer, chain the premultiplied `over` per creature in a fixed CPU-supplied depth
   order (deep fish → kraken → whale → gull shadows on top); interior opaque texels
   simply replace what's below, real blending only happens on edges [24][25][23]. Track
   running alpha alongside color if layers stack [23]. This is exactly how the SDF
   creatures already composite — sprites slot into the same chain, so **sprite-vs-SDF
   occlusion is just their position in the chain**.

6. **Water-depth tint and dissolve compose cleanly with premultiplied samples.** A
   uniform scale of a premultiplied (rgb, a) pair commutes with the over-blend [17], so:
   fade/dissolve = multiply the whole premultiplied sample by a factor; depth tint =
   multiply rgb by the tint after premultiplying [24][19]. For the "erosion" dissolve
   look, hard-threshold a noise channel against alpha (a shape edit — Porter/Duff alpha
   is *shape*, not glass [25]); the whale-squid research's directional-dissolve recipes
   apply unchanged to sprite alpha.

7. **The derivative trap (real spec landmine).** Implicit derivatives from mipmapped
   `texture2D` fetches — and explicit `fwidth`/`dFdx` for edge AA — are **undefined
   inside varying (per-pixel divergent) control flow** [7], which is exactly a
   per-creature branch. Mitigation: no mipmaps on the atlas (recommended), or compute
   `dFdx(uv)/dFdy(uv)` unconditionally at the top of `main()` and use
   `texture2DGradARB()` (ARB_shader_texture_lod, GLSL-1.20-era) inside branches [7].

8. **Loading: Vrui's Images library does everything needed — zero new dependencies
   [local].** Verified against `/usr/local/include/Vrui-14.1/Images/`: PNG compiled in
   (`IMAGES_CONFIG_HAVE_PNG 1` in Config.h), readers for PNG/JPEG/TIFF/BMP/GIF/PNM
   present, `Images::readGenericImageFile(const char*)` returns a `BaseImage` preserving
   channels (RGBA for RGBA PNGs); the decoded image uploads itself via the member
   `image.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, false)` — it internally sets
   `GL_UNPACK_ALIGNMENT` etc. [34][35][36]. BaseImage's coordinate convention is
   bottom-left origin, matching GL samplers [34]. With `padImageSize=true` it pads NPOT
   images up to POT with content at origin — if used, frame-rect UV math must use the
   *padded* texture size [35]. Wire it in like every other texture the sandbox owns:
   `glGenTextures`/bind in `initContext`, one upload, bind to a spare texture unit, add a
   `sampler2D` uniform to `SurfaceAddAbyss.fs`.

9. **Assets: fish/kraken are solved cheaply, whale partially, gull is a gap.**
   Best-license options found: **Tiny Creatures** (CC0, includes whale + kraken/squid +
   many fish — but 16×16 px static sprites, needs redraw/upscaling for projection scale)
   [40]; **Kenney Fish Pack 2.0** (CC0, 120 PNGs + spritesheet) [41]; CraftPix free
   octopus/jellyfish/shark/turtle pack (real idle/attack/death flipbook frames,
   royalty-free but EULA text unverified) [46]; **Basic Whales** (CC-BY 4.0, includes
   scalable SVG) [42]. **No ready-made gull/seagull-shadow sprite sheet surfaced
   anywhere** — one 32×32 itch.io seagull animation exists with unverified license [49].
   Given the exhibit's projector scale and the "shadow silhouette" style, **authoring
   silhouettes in Aseprite (or generating with Retro Diffusion, which grants commercial
   rights on outputs [51]) is likely less work than adapting 16 px pixel art.** Pipeline:
   Aseprite CLI batch-exports packed atlas + JSON frame metadata in one command
   (`aseprite -b *.ase --sheet-pack --sheet atlas.png --data atlas.json --list-tags`,
   with `--shape-padding 2 --extrude`) [28].

10. **Projection reality check: contrast must come from hue/brightness, never darkness.**
    A projector cannot render black — dark sprite regions read as "sand + black-level"
    [53]; vivid imagery needs light, diffuse surfaces and controlled ambient light
    [52]; slopes dim projected pixels by cosine falloff (correctable per-pixel from the
    height field the shader already has) [52]. Sprites are screen-space composites, so
    they are **not** bound by the Kinect's 640×480 sensing grid — they can exploit the
    projector's full resolution (~1 mm/px at the reference 40″ box) [55]. Design bold,
    bright, saturated silhouettes with strong hue contrast against the active colormap;
    on our dark abyss palettes, brightness is the lever. No quantitative
    minimum-size/contrast thresholds survived verification (see Gaps).

---

## 1. Atlas sampling & bleed prevention in GLSL 1.20 (criterion 1)

**a) Texture target choice.** Two period-correct options:
- `GL_TEXTURE_2D` + `texture2D()`: normalized [0,1] UVs, mipmap-capable, POT-safe
  everywhere. NPOT support in GL 2.0+ exists but was historically spotty on integrated
  drivers — padding the atlas to POT is the conservative move [32].
- `GL_TEXTURE_RECTANGLE_ARB` + `texture2DRect()`: native NPOT, but coordinates are
  **unnormalized pixel-space** [0..w]×[0..h], **no mipmaps** (GL_LINEAR only), and only
  clamp-family wrap modes [1]. The sandbox already uses rectangle textures for
  bathymetry, so mixing one `sampler2D` atlas alongside existing `sampler2DRect`
  samplers in one shader is normal — just don't mix the two UV conventions in one
  expression [1][6].

**Recommendation: POT `GL_TEXTURE_2D`.** The atlas is authored, so making it 1024² or
2048² is free, and mipmap-freedom (b) plus normalized-UV frame math is simpler.

**b) Bleeding: the three real mechanisms and their fixes.**
1. *Bilinear filtering across a cell border* — the filter footprint (±½ texel) reaches
   the neighboring sprite. Fix at authoring time: gutters (≥1 px for GL_LINEAR without
   mips; a 1 px default is the practitioner baseline [3], 2 px is safer) plus extruded
   (duplicated) edge pixels [28]; fix at sampling time: inset each frame's UV rect by
   half a texel per edge (`0.5/atlasW`, `0.5/atlasH`) [5][2]. Do both; neither alone
   covers rotation/scaling extremes. Note the naive full-inset variant visibly squashes
   the outermost pixel row — half-texel inset against an extruded border avoids that
   artifact [2].
2. *Mip-level blending* — at coarse mip levels one texel spans multiple sprites; the
   corruption is baked into the mip chain and no UV trick fixes it [2]. Options:
   `GL_TEXTURE_MAX_LEVEL` clamping (one documented approach among several, e.g. Apple's
   atlas guidance [2]) or padding that doubles per retained mip level (8 px
   for mips 0–3 in one practitioner report [3]). **Recommended: no mipmaps at all** —
   the fixed projector geometry means sprites render near-constant scale.
3. *Anisotropic filtering* — elongated sample footprints can cross cell borders
   independent of the above; leave it off for the atlas sampler [2].

**c) The refuted claim worth remembering.** A Khronos-forum claim that normalized
coordinates "can never land on texel boundaries because the space divides by 2^n−1" was
**refuted 6-0 by verifiers**: the 2^n−1 divisor belongs to OpenGL's normalized-*integer
attribute* conversion, not to float texture-coordinate sampling (OpenGL 2.1 spec §3.8.8)
[2]. Standard float UV math (`(i+0.5)/size` for texel centers) is exact enough; don't
contort the shader around that myth. Related: **GLSL 1.20 has no `round()` built-in and
no `texelFetch` (1.30+)** — snap with `floor(x)` / `floor(x+0.5)` [2][6].

*Confidence: high — the mechanisms and fixes are multi-source and survived adversarial
verification; the specific gutter widths (1 vs 2 px) are practitioner convention, not
spec.*

## 2. Flipbook animation math (criterion 2)

The full recipe is in Answer #3. Supporting detail:

- **Frame selection** is `floor(mod(phase + ε, N))` with ε ≈ 1e-5 guarding float-boundary
  flicker at frame edges — Unity's shipped Flipbook node formula, independently
  corroborated by community GLSL flipbook snippets [8].
- **Cell decomposition**: `col = mod(frame, COLS)`, `row = floor(frame/COLS)` with a
  vertical flip term, then `uv = (cellOrigin + inset) + localUV * (cellSize − 2·inset)`
  where `cellSize = 1/vec2(COLS, ROWS)` [8].
- **Crossfade** (`mix(sample(i0), sample(i1), fract(f))`) is the standard smoothing fix,
  reached independently by Catlike Coding (`lerp(baseMap, tex(uvB), blendZ)`) and Klemen
  Lozar (SubUV, "next = current + 1", `frac()` as alpha) [10][11]; it makes low frame
  counts acceptable (16 frames over 5 s = 3.2 fps raw [10]) — cheaper in atlas memory
  than authoring more frames, at +1 texture fetch.
- **Speed is a separate per-creature uniform** from layout (rows/cols) — one shared atlas
  format, per-creature playback rates (slow whale fluke vs. quick fish flicks) [9][8].
  CPU-driven phase and time-driven phase are interchangeable inputs to identical math
  [8] — keep the existing `AbyssGame.cpp` pattern of uploading per-creature phase.
- **Known artifacts**: vertical scrambling from the top-left/bottom-left origin mismatch
  (fix: row flip or flip rows at load) [8]; **uniform-phase strobing** — if every pixel
  of a surface crosses the blend boundary simultaneously the whole sprite visibly pulses;
  vary phase per creature (already natural here) [9].

*Confidence: high — formula-level agreement across three independent sources; several
"quotes" in findings were verifier-flagged as paraphrases of Unity docs, but the shipped
FlipbookNode.cs source confirmed the math itself.*

## 3. Compositing architecture: in-shader uniform arrays vs. a separate quad pass (criterion 3)

**The evidence, both directions:**
- For a *separate pass* (textured quads or point sprites): retains hardware culling/
  batching; a quad's fill cost is proportional to sprite coverage, vs. a full-screen pass
  paying every pixel [12][15]; point sprites (core GL 2.0) need 1 vertex per creature but
  generate axis-aligned UVs only — rotation must be done in-shader anyway, and the whole
  bound texture maps to the point square, so atlas sub-rect selection also lands back in
  the shader [15]. The bgolus write-up explicitly frames full-screen evaluation as suited
  to "single complex impostors," not many objects [12].
- For *in-shader* (current architecture): the killer constraints are (i) uniform-array
  capacity — real 2011-era integrated hardware reports `GL_MAX_FRAGMENT_UNIFORM_COMPONENTS
  = 1024` (≈256 vec4) [16], far above a dozen creatures × a few vec4s; (ii) **loop-bound
  discipline** — uniform-bounded loops prevent unrolling and have documented
  correctness/portability problems on GLSL-1.20-era hardware, while compile-time-constant
  bounds with per-slot active flags are the safe variant [14]; (iii) per-pixel O(creatures)
  looping is the flagged anti-pattern whose worst case is a GPU driver reset — bounded
  rosters and per-pixel early-outs are what keep it safe [13]; (iv) unbalanced branches
  cost registers sized to the largest path across the whole pass [56].

**Recommendation (synthesis): stay in-shader.** Decisive project factors: the roster is
small and capped; the pipeline is a single pass with no depth buffer, and occlusion/tint/
dissolve integration happens per-pixel in that pass; the SDF creatures already prove the
pattern (bounded per-creature loop + distance early-out). A separate blended pass is the
right call only if the roster ever grows to schooling-fish scale (dozens+ of independent
sprites) — at which point bgolus's hybrid (each creature's math evaluated on its own
small quad) is the migration path, not point sprites [12]. If per-creature data ever
outgrows uniforms, the era-appropriate fallback is packing state into a small RGBA float
texture (texture reads benefit from cache; TBOs/SSBOs/UBOs all postdate GL 2.1) [13].

*Confidence: high on the constraints (spec + multi-vote verified); the recommendation
itself is a synthesis judgment on project fit, not a sourced benchmark — no source
measured this exact workload on Intel-class GPUs (see Gaps).*

## 4. Alpha compositing & edge quality (criterion 4)

- **Premultiplied over-operator, hand-coded**: `out.rgb = s.rgb + (1−s.a)·dst.rgb` (and
  `out.a = s.a + (1−s.a)·dst.a` when stacking) [17][23]. Straight-alpha `mix()` carries
  an error term `x(1−x)(c₁a₂+a₁c₂−a₁c₁−a₂c₂)` that peaks at half-coverage — i.e. exactly
  on anti-aliased silhouette edges [17]. Premultiplication also makes repeated `over`
  composition closed (no divide, defined at a=0) — required once creatures stack [20].
- **Premultiply in-shader at sample time** (`s.rgb *= s.a`) keeps the atlas an ordinary
  straight-alpha PNG and folds tint/opacity into one expression:
  `out.rgb = texel.rgb·texel.a·tint.rgb·fade + (1−texel.a·fade)·water.rgb` [19].
- **Author the atlas defensively anyway**: bleed/dilate opaque RGB into transparent
  texels (GTA V does this on foliage atlases; tools: Photoshop Solidify, GIMP plugins)
  because bilinear filtering reads transparent-texel RGB regardless of blend math, and
  many exporters flatten it to white/black on save [18].
- **Fixed-function equivalents** (`glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`) don't
  apply — this pipeline composites in-shader; the formulas port, the API calls don't
  [18][21].
- **Color-space caveat**: compositing is only physically correct in linear space;
  premultiply-then-sRGB-convert orderings produce black outlines where same-color sprites
  overlap (Bevy shipped this bug) [22]. SurfaceAddAbyss works in its own colormap space
  end-to-end, so this mostly means: don't premultiply in an image editor *and* again in
  the shader.
- **Edge AA**: the sprite's own alpha ramp (authored + bilinear) is the AA; `fwidth`-based
  sharpening is available in GLSL 1.20 but subject to the derivative rule (§Answer 7).
- **discard vs. blend**: no source measured the tradeoff for this case (see Gaps); since
  the composite is arithmetic inside one pass (no early-Z to preserve per-sprite),
  `discard` buys nothing here — plain blending is right.

*Confidence: high — this was the best-covered facet; the core math is primary-source
(Quílez, Porter/Duff via Smith) and verifier-corroborated from multiple directions.*

## 5. Loading pipeline: authoring → packing → Vrui → GL texture (criterion 5a)

**Authoring/packing.**
- **Aseprite** covers the whole authoring pipeline: tags per animation (Forward/Reverse/
  Ping-pong playback modes map directly onto CPU-side clip logic) [29]; GUI or CLI export
  to horizontal/vertical/matrix/packed sheets [27]; batch CLI producing atlas + JSON
  metadata in one command — include `--list-tags` or the JSON lacks frameTags — with
  `--border-padding/--shape-padding/--inner-padding` and `--extrude` for bleed margins
  [28]. Parse the JSON once at startup into (creature, clip) → frame-rect tables.
- **free-tex-packer** (MIT, web/desktop/CLI) is the free TexturePacker alternative if
  packing pre-rendered PNGs from other tools; its JSON/XML output needs a small custom
  parser (or a Mustache template emitting exactly what `AbyssGame.cpp` wants) [31].

**Vrui loading [local — verified against installed Vrui-14.1 headers].**
- PNG support is compiled in: `IMAGES_CONFIG_HAVE_PNG 1` (Images/Config.h); readers
  present for PNG/JPEG/TIFF/BMP/GIF/PNM/IFF/BIL [local]. PNG/JPEG are libpng/libjpeg
  wrappers (already system deps) [33][37].
- Current API: `Images::BaseImage img = Images::readGenericImageFile("atlas.png");`
  (ReadImageFile.h; the older `readImageFile`/`readTransparentImageFile` RGB/RGBA calls
  still exist but are marked deprecated) [local][33].
- Upload: `img.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, false)` — a member on the image;
  it sets `GL_UNPACK_ALIGNMENT 1` and zeroes skip/row-length state internally, so no
  manual `glPixelStorei` bookkeeping [34][35]. A `glTexImage2DMipmap` variant exists but
  is unneeded (no-mipmap plan). With `padImageSize=true` NPOT images are padded up to POT
  (content at origin, uploaded via `glTexSubImage2D`) — then frame-UV math must divide by
  the padded size, so simply author POT atlases [35].
- Row order: BaseImage is documented bottom-left-origin, matching GL [34]. Whether the
  PNG reader flips rows during decode is an inference from that invariant — **verify with
  a test image on first integration** (a vertically-flipped atlas is instantly obvious).
- `Images::TextureSet` exists (multi-context texture management with per-texture
  `texCoordMin/Max`) [38], but the sandbox's existing pattern — manual GLuint in
  `initContext` per `GLObject` — is simpler and matches `ShowEarthModel`'s canonical
  usage (`glGenTextures` + `img.glTexImage2D(...)`) [36].
- Raw-GL fallback if ever needed: `glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
  GL_RGBA, GL_UNSIGNED_BYTE, pixels)` (+ `GL_UNPACK_ALIGNMENT 1` for tight rows) [32].

*Confidence: high — the load-bearing Vrui facts are verified against the exact installed
version rather than any (stale-mirror) web source.*

## 6. Sprite assets: named sources + AI generation (criterion 5b)

| Asset | License | Covers | Caveats |
|---|---|---|---|
| Tiny Creatures (OpenGameArt) [40] | CC0 | whale, kraken (squid/octopus variants), many fish, dolphin | 16×16 px, thick outlines, static (no flipbook frames) |
| Kenney Fish Pack 2.0 (OpenGameArt) [41] | CC0 | fish, sea creatures, tiles | attribution optional; frame layouts unspecified |
| CraftPix octopus/jellyfish/shark/turtle freebie [46] | royalty-free (EULA text unverified) | kraken-substitute octopus + others, **with** idle/attack/hurt/death flipbook frames | license page not fetched — check before shipping |
| Basic Whales (OpenGameArt) [42] | CC-BY 4.0 | whale only | includes SVG (rescalable); attribution required |
| Colored Fish / Fish Sprite Sheet (OpenGameArt) [43][44] | CC0 / CC-BY 3.0 | fish | 32×32-class pixel art |
| Kenney mega-bundle (itch) [45] | CC0 | 60k+ assets incl. 2D sprites | marine coverage unenumerated |
| Seagull Flying Animation (itch) [49] | **unstated** | the only gull found | 32×32; license must be checked |
| CraftPix Water Monsters (premium) [47] | paid | shark/crab/octopus with rich animation sets | no whale/kraken/gull |

**The gull-shadow is a genuine asset gap** across every source swept [40][49][50]. Since
gulls render as shadow silhouettes anyway, authoring 4–8 frames in Aseprite is trivial
compared to license archaeology.

**AI generation:** Retro Diffusion (Astropulse) — custom pixel-art model, sprite-sheet
generation on the website version (not the Aseprite plugin), outputs owned by the creator
with commercial rights, trained on licensed art [51]. Marine-creature quality is
unverified [51]; SD+ControlNet frame-consistency workflows went uncovered (Gaps). Local
note (uncited, project knowledge): the Meshy pipeline used elsewhere in this shop could
also render 3D models to 2D frames.

*Confidence: medium-high on licenses of the named packs (verifier-corroborated,
perishable — recheck at download time); the coverage conclusion (no gull, no single pack
covers the roster) is high.*

## 7. Projected legibility on sand (criterion 6)

- **Hard physical constraints** (Raskar/Bimber spatial-AR canon): projectors add light —
  black is unprojectable; intended-black regions read at ambient + black-level [53].
  Vivid imagery needs light-colored diffuse surfaces; dark/specular (wet!) sand caps
  achievable contrast regardless of shader effort [52]. Ambient room light directly
  erodes contrast — partially an operations problem, not a shader problem [52].
- **Non-flat surface effects**: cosine falloff dims obliquely-lit slopes; the standard
  SAR fix is premultiplying projected intensity by surface-orientation weights — the
  shader already has the height field to derive normals, so a per-pixel brightness
  compensation under sprites is feasible if slope-dimming proves visible [52]. Projected
  labels on non-planar/textured surfaces degrade via deformation, contrast reduction, and
  self-shadowing (Iwai et al., IEEE TVCG **2013**) [54].
- **Resolution**: system sensing is Kinect-bound (640×480; ≈1.56 mm nominal / ~5 mm
  effective at the 40″ reference box), but sprites are screen-space — they can use the
  projector's full grid (~1.0 mm/px at reference geometry; finer than sensing) [55]. So
  sprite legibility is contrast-limited, not resolution-limited.
- **Actionable design rules** (synthesis of the above): bright saturated fills, contrast
  by hue against the active colormap, no reliance on dark shading; bold simplified
  silhouettes with thick light outlines; test on the real dark abyss palettes early —
  the palette, not the atlas, may be the binding constraint.
- **Quantitative thresholds (minimum px size, contrast ratios) did not survive**: the
  AVIXA DISCAS/ISCR numbers never got extracted, and one paper's "60° oblique = 2×–∞
  attenuation" claim was verifier-corrected as a misreading of the source's model. See
  Gaps.

*Confidence: medium — the physics is primary-source and verified; the design rules are
inference from it; the quantitative layer is missing.*

## 8. Performance on the integrated-GPU target (criterion 7)

- **Texture fetches are the most expensive common shader op class** (verifier-tempered:
  conditional on cache behavior, not an absolute) — swapping SDF ALU math for atlas
  fetches is a bandwidth trade, so keep fetches to 1–2 per creature per covered pixel
  (2 only during crossfade) and skip fetches entirely outside each creature's bounding
  region [56].
- **Format**: RGBA8 atlas (compact formats reduce bandwidth; >32 bpp textures may
  bilinear-filter at reduced rate on some GPUs — AMD/Arm vendor docs corroborate) [56].
  Atlas size is not a binding constraint (8192 max texture size reported on 2011-era
  Intel GMA [16]); 1024²–2048² RGBA8 (4–16 MB) is comfortable.
- **Branch/register discipline**: compilers allocate registers for the largest branch
  path across the whole full-screen pass — keep the sprite path lean and structurally
  similar to the SDF path rather than adding one huge divergent branch [56].
- **Uniform updates per frame** (per-creature state) are anecdotally free on modern
  drivers [57] — and the sandbox already updates per-creature uniforms every frame, so
  this adds nothing new.
- **Not available at GL 2.1** (don't chase these): compute-shader full-screen conversion,
  UBOs/TBOs/SSBOs, `texelFetch`, sample-rate shading [56][13][6].
- **Overdraw guidance from mesh pipelines doesn't apply** — a full-screen pass shades
  every pixel by design; the cost lever is per-pixel work inside creature footprints, not
  draw order [56].

*Confidence: high on the qualitative levers (multi-source, vendor-corroborated); no
workload-specific benchmark exists for this exact shader on Intel-class hardware.*

## 9. Integration with SDF creatures & the water sim (criterion 8)

- **One compositing chain**: evaluate layers back-to-front (water base → deep creatures →
  shallow → gull shadows) applying premultiplied `over` per layer; sprites and SDF
  creatures are interchangeable links in the chain, so cross-occlusion falls out of chain
  order, supplied per-creature from `AbyssGame.cpp` state [24][25][23].
- **Tint by water depth**: multiply the premultiplied sprite rgb by the depth-tint factor
  before the `over` — GPU Gems' opacity-weighted-color rule; do NOT tint straight-alpha
  color and premultiply after (fringing returns at edges) [24].
- **Dissolve**: threshold a noise channel against sprite alpha (hard step for the ragged
  "erosion" look; Porter/Duff frames alpha as shape) and reuse the directional-dissolve
  driving (distance-to-mouth gradient etc.) from the whale-squid research unchanged
  [25][24].
- **What NOT to import**: weighted-blended OIT (needs MRT + resolve pass; solves unordered
  transparency, which this game doesn't have — creature order is CPU-known) [26]. The one
  transferable nugget from that literature is, again, premultiplied alpha [26].

*Confidence: high on the compositing math (primary sources); the dissolve-on-sprites
combination is well-grounded synthesis (each half verified, the combination is ours).*

---

## Contested / corrected / refuted claims (what verification changed)

731 verification votes ran; corrections were mostly scoping refinements, but several are
load-bearing:
- **REFUTED (6 votes against): "normalized UVs can't hit texel boundaries because of a
  2^n−1 divisor."** That divisor is the normalized-integer *attribute* conversion, not
  texture-coordinate sampling (GL 2.1 spec §3.8.8). Standard float UV math is fine [2].
- **CORRECTED: "use floor() not round() because round() adds a 0.5-texel bias."** The
  practical advice stands trivially — **`round()` does not exist in GLSL 1.20** — and the
  robust texel-snap is `(floor(uv·size)+0.5)/size`, not a bare floor-divide [2].
- **CORRECTED: "GL_TEXTURE_MAX_LEVEL clamping is *required* for mipmapped atlases."**
  It's one documented option (Apple's ES guide recommends it; jME shipped it as a fix),
  not the only one — padding-per-mip-level and no-mipmaps are equal citizens [2][3].
- **CORRECTED: the "256 uniform vec4s compile, 1024 fail" forum datapoint came from a
  GLSL 4.30 shader**, not 1.20 — the real 1.20-era bound is `GL_MAX_FRAGMENT_UNIFORM_
  COMPONENTS` (1024 components observed on 2011 Intel [16]) [13].
- **CORRECTED: "texture fetch is the single most expensive shader operation"** —
  overstated; vendor docs treat it as conditional on cache/bandwidth [56].
- **CORRECTED: the ">60° oblique projection = exponential brightness collapse" claim**
  misread its source's radiometric model; the mechanism (1/cosθ falloff) is real, the
  specific framing was the claim author's [53].
- **Single-source, treat as caution not fact**: "uniform-bounded loops silently no-op on
  SM4-class hardware" — hedged forum testimony, uncorroborated; the safe-variant advice
  (constant bounds) doesn't depend on it [14].
- **Perishable**: pack licenses/prices (CraftPix EULA unverified; SuperPNG-style
  transparent-RGB-preserving exporters reportedly aging poorly as of 2025) [18][46].
- **Date fix**: the projected-label legibility paper is 2013, not 2012 [54].

## Gaps (honest) + coverage statement

| Criterion | Covered? | Strength |
|---|---|---|
| 1. Atlas UV math + bleed prevention | ✅ | High (§1) |
| 2. Flipbook selection + crossfade | ✅ | High (§2) |
| 3. Architecture comparison + recommendation | ✅ | High constraints; recommendation is reasoned synthesis (§3) |
| 4. Alpha/AA best practice | ✅ | High (§4) |
| 5. Asset pipeline (authoring/packing/loading + sources) | ✅ | High pipeline+Vrui [local]; assets partial — gull gap (§5–6) |
| 6. Projection legibility on sand | ⚠️ Partial | Physics high; **quantitative thresholds missing** (§7) |
| 7. Integrated-GPU performance | ✅ | High qualitative; no workload benchmark (§8) |
| 8. Integration with SDF/water | ✅ | High (§9) |

Genuine gaps:
- **No quantitative projected-legibility numbers** (minimum sprite size in px/cm,
  contrast ratios): the AVIXA DISCAS/ISCR standards never yielded extractable values.
  Mitigation: they're cheap to determine empirically on the rig in minutes.
- **No benchmark of this exact workload** (full-screen GLSL 1.20 pass + atlas sampling on
  Intel/Mesa-class GPUs) — perf guidance is qualitative. Mitigation: the change is
  incremental; profile with the existing synth-Kinect harness.
- **Vrui PNG row-flip behavior** is inferred from BaseImage's documented bottom-left
  convention, not read from decoder source — one test image settles it.
- **Gull/seagull sprite sheet**: absent from every source found; author or generate.
- **CraftPix EULA text, commercial TexturePacker, SD+ControlNet frame-consistency
  workflows**: unfetched/uncovered.
- **discard-vs-blend measured cost on this hardware**: unmeasured anywhere found (moot
  under the recommended single-pass arithmetic composite).

## Sources (57; fetched 2026-07-09 → 2026-07-11 unless noted; * = bot-blocked to curl but read by an agent)

1 https://developer.download.nvidia.com/opengl/specs/GL_ARB_texture_rectangle.txt · 2 https://community.khronos.org/t/texture-atlas-bleeding-issue-on-3d-sprites-w-gl-nearest/105414 · 3 https://talk.dengine.net/discussion/2897/texture-atlas-border-padding-size · 4 https://docs.unity3d.com/6000.1/Documentation/Manual/sprite/atlas/sprite-atlas-reference.html · 5 https://devcry.heiho.net/html/2017/20170930-opengl-spritesheet.html · 6 https://community.khronos.org/t/is-sampler2drect-really-necessary/58641 · 7 https://www.opengl.org/pipeline/article/vol001_5/ · 8 https://docs.unity3d.com/Packages/com.unity.shadergraph@16.0/manual/Flipbook-Node.html · 9 https://docs.unity3d.com/Packages/com.unity.shadergraph@17.2/manual/Shader-Graph-Sample-Feature-Examples.html · 10 https://catlikecoding.com/unity/tutorials/custom-srp/particles/ · 11 https://www.klemenlozar.com/frame-blending-with-motion-vectors/ · 12 https://bgolus.medium.com/rendering-a-sphere-on-a-quad-13c92025570c · 13 https://community.khronos.org/t/need-more-than-max-possible-size-of-uniform-value-arrays-in-fragment-shader/104834 · 14 https://community.khronos.org/t/can-for-loops-terminate-with-a-uniform/61427 · 15 https://registry.khronos.org/OpenGL/extensions/ARB/ARB_point_sprite.txt* · 16 https://www.geeks3d.com/20110914/quick-test-intel-gma-driver-8-15-10-2509-opengl-extensions/ · 17 https://iquilezles.org/articles/premultipliedalpha/* · 18 https://www.adriancourreges.com/blog/2017/05/09/beware-of-transparent-pixels/ · 19 https://snorristurluson.github.io/AlphaBlending/ · 20 https://www.cs.princeton.edu/courses/archive/fall00/cs426/papers/smith95a.pdf · 21 https://registry.khronos.org/OpenGL-Refpages/gl2.1/xhtml/glBlendFunc.xml* · 22 https://github.com/bevyengine/bevy/issues/6315 · 23 https://en.wikipedia.org/wiki/Alpha_compositing · 24 https://developer.nvidia.com/gpugems/gpugems/part-vi-beyond-triangles/chapter-39-volume-rendering-techniques · 25 https://ssp.impulsetrain.com/porterduff.html · 26 http://casual-effects.blogspot.com/2014/03/weighted-blended-order-independent.html · 27 https://www.aseprite.org/docs/sprite-sheet/ · 28 https://www.aseprite.org/docs/cli/ · 29 https://www.aseprite.org/docs/tags/ · 30 https://www.aseprite.org/docs/exporting/ · 31 https://github.com/odrick/free-tex-packer · 32 https://docs.gl/gl2/glTexImage2D · 33 https://web.cs.ucdavis.edu/~okreylos/ResDev/Vrui/Documentation/OverviewImages.html (stale-mirror caveat; superseded by local headers) · 34 https://raw.githubusercontent.com/vrui-vr/vrui/main/Images/BaseImage.h (mirror; verified against /usr/local/include/Vrui-14.1) · 35 https://raw.githubusercontent.com/vrui-vr/vrui/main/Images/BaseImage.cpp (mirror; same caveat) · 36 https://github.com/KeckCAVES/Vrui/blob/master/ExamplePrograms/ShowEarthModel.cpp (stale mirror; pattern confirmed in local ExamplePrograms) · 37 https://github.com/vrui-vr/vrui (mirror; canonical: https://github.com/Doc-Ok/Vrui) · 38 https://github.com/vrui-vr/vrui/blob/main/Images/TextureSet.h (mirror) · 39 https://alek-tron.com/TextureOrigins/TextureOrigins.html · 40 https://opengameart.org/content/tiny-creatures · 41 https://opengameart.org/content/fish-pack-0 · 42 https://opengameart.org/content/basic-whales · 43 https://opengameart.org/content/colored-fish · 44 https://opengameart.org/content/fish-sprite-sheet · 45 https://kenney.itch.io/kenney-game-assets · 46 https://craftpix.net/freebies/octopus-jellyfish-shark-and-turtle-free-sprite-pixel-art/* · 47 https://craftpix.net/product/water-monsters-pixel-art-sprite-sheet-pack/* · 48 https://www.deviantart.com/craftpix/art/Free-Water-Enemies-Sprite-Pixel-Art-Pack-1233537253 · 49 https://itch.io/game-assets/tag-seagull · 50 https://itch.io/game-assets/free/tag-ocean · 51 https://astropulse.itch.io/retrodiffusion · 52 https://web.media.mit.edu/~raskar/RaskarPapers/01afrigraphSpatialAR.pdf · 53 https://pages.cs.wisc.edu/~dyer/cs534/papers/SAR.pdf · 54 https://pubmed.ncbi.nlm.nih.gov/23744270/ · 55 https://web.cs.ucdavis.edu/~okreylos/ResDev/SARndbox/Instructions.html · 56 https://interplayoflight.wordpress.com/2020/02/17/ways-to-speedup-pixel-shader-execution/ · 57 https://osg-users.openscenegraph.narkive.com/UgrssV2l/shader-uniform-performance-question-s

**[local]** = verified directly against the installed Vrui-14.1 at
`/usr/local/include/Vrui-14.1/Images/` (Config.h, ReadImageFile.h, ImageReader*.h) on
2026-07-11 — authoritative over any web mirror per project policy
([[vrui-canonical-source]]; canonical repo: https://github.com/Doc-Ok/Vrui).
