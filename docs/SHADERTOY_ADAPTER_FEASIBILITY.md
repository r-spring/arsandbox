# Shadertoy Adapter — Feasibility Analysis

**Date:** 2026-07-08
**Subject:** `docs/SHADERTOY_ADAPTER_HANDOFF.md` (design-only handoff, no code exists) and its use
as a vehicle for the brainstorm shortlist in
`docs/research/research-shadertoy-worlds-brainstorm-2026-07-08.md` §5.
**Method:** every integration-API claim in the handoff was verified against source (file:line
evidence below); the handoff's generated wrapper, bridge, and composite shaders were compiled
and run **on this machine's live GL driver** by a standalone probe; each shortlist idea was
mapped against what an offscreen overlay pass can and cannot see. All claims independently
reviewed. Run artifacts: `.ultra/shadertoy-feasibility/` (probe source + raw results:
`probe/probe.cpp`, `probe/probe-run.txt`).
**Line-ref anchor:** verified at `b1c1c14`, re-checked and updated against `80eb779`
("WIP: world auto-cycle", committed *during* this analysis — it shifts `Sandbox.cpp` by
~+30 lines near the pipe handlers and ~+200 lines from the frame/display code onward, and
touches `SurfaceRenderer.cpp`/`WaterTable2.*`; re-verify refs if that WIP evolves).

---

## 1. Verdict

**Building the adapter: GO.** Every risky assumption in the handoff was probe-verified on the
real driver, and every integration point exists in source essentially as described (corrections
in §3). Estimated effort for Milestones 1–4: **2–4 focused days** (~600–800 LOC C++ + 3 small
shaders), with the two scariest risks (GLSL compatibility, uniform lockstep) now retired
empirically.

**Using it to implement the brainstorm shortlist: NO — wrong vehicle for 10 of 10 entries.**
The adapter composites a finished color texture *on top of* the surface shader's output via a
luminance-keyed blend (handoff §15). Eight of the ten shortlist entries need to *modify the
base color pipeline itself* (warp the colormap lookup, comb the lava color, whiten dry terrain
before the water mix) — impossible from a post-composite overlay. The other two are
config/palette-only and don't involve the adapter at all. Direct SurfaceAdd-style edits are
both the correct and the cheaper path for all of them (25–170 LOC each, mostly zero new
uniforms — §4).

**The adapter is still worth building — for what it's actually good at (§5):** running curated
Shadertoy ports as show-mode overlays (its stated primary goal), additive/emissive effects
where overlay semantics are correct, and as a hot-reload prototyping bench for shader
techniques that later get ported into SurfaceAdd layers.

---

## 2. Empirical probe results (live driver)

Probe: standalone GLX pbuffer app, ARB shader-object entry points, **no `#version` line** —
exactly matching the codebase's legacy compile path. Reviewer reran it and reproduced results
byte-for-byte.

| Check | Result |
|---|---|
| Context | GL 4.6 **Compatibility Profile**, Mesa 25.0.7, AMD Radeon 660M (radeonsi) |
| Extensions | NPOT, EXT_framebuffer_object, ARB_texture_rectangle, ARB_shader_objects/fragment/vertex: **all present** |
| Generated wrapper (§12 header + §20 Template + `main()` wrapper) | **compiles clean**, empty info log |
| Fullscreen VS (§9), ChannelBridge (§14, `sampler2DRect`), SurfaceAddShadertoy (§15, all 5 blend branches) | **all compile clean** |
| Link wrapper+VS | **PASS** |
| 640×480 NPOT `GL_TEXTURE_2D` + FBO | **GL_FRAMEBUFFER_COMPLETE_EXT** (512×512 POT control also complete) |
| End-to-end offscreen render + readback | **PASS** — Template rendered real, spatially-varying pixels (center `22,225,104` ≠ edge `5,20,45`) |

Probe caveats (honest limits of the evidence):
- Bridge and composite shaders were compile-tested, not link/run-tested (composite got a dummy `main()`).
- Array-uniform naming (`iChannelTime` vs `iChannelTime[0]`) was **not** actually probed — Template uses no arrays, so both forms returned −1. Verify when the first array-using toy lands.
- Uniforms a toy doesn't reference are **optimized out** (location −1): only `iResolution`, `iTime`, `iMouse`, `iChannel1` survived for Template. This is safe with this codebase's `Shader` class — see §3.

## 3. Handoff corrections (verified against source)

The handoff is broadly accurate. The deltas that matter when implementing:

1. **`Shader::swap()` is unnecessary** (handoff §12 note). `Shader::link()` deletes the old
   program only *after* a successful relink (`Shader.cpp:91–104`), and a compile failure throws
   before touching the link list — so recompiling in place on the existing `Shader` object
   already gives "keep last valid shader" semantics for free.
2. **Optimized-out uniforms are safe, but order matters.** `Shader::link()` auto-resets
   `numUniforms` to the *active* count (`Shader.cpp:101–104`), so `setNumUniforms(17)` must be
   called **after** `link()` — the handoff's §12 sketch already does this. The "uniform not
   found" throw in `setUniformLocation` is disabled (`#if 0`, `Shader.cpp:144–147`); −1
   locations are stored and their positional uploads become silent GL no-ops. No desync.
3. **Surface uniform worst case is `setNumUniforms(39)`** at `SurfaceRenderer.cpp:480` (the
   handoff's example sketch used 38). Registration block ≈ lines 482–565, upload block
   ≈ 1016–1157 — lockstep as described.
4. **No grid-size uniform exists today** — `waterTexCoord` is emitted by runtime-assembled
   vertex-shader strings and only `waterCellSize` is uploaded (`SurfaceRenderer.cpp:1103`). The
   proposed `shadertoyWaterGridSize` uniform is genuinely required for normalized UVs
   (`waterTable->getSize()` exists: `WaterTable2.h:156`).
5. **`glCompileFragmentShaderFromStrings` is real** (used at `SurfaceRenderer.cpp:468`,
   declared in Vrui's GL support headers, not repo-local). `compileVertexShader` /
   `compileFragmentShader` per `ShaderHelper.h:28–29`; `CONFIG_SHADERDIR` via
   `Config.h.template:26` + `makefile:127`.
6. **Integration points confirmed:** `display()` has `GLContextData` + `TextureTracker`
   (`Sandbox.cpp:3487`) with the field updates following it (offscreen precedent:
   `crustField->runSteps` at ≈3583) before surface render at ≈3653 — the adapter render call
   slots there. Control-pipe token chain: ≈2608–3435. Config block: ≈817–947. Makefile:
   insert in `SARNDBOX_SOURCES` after `PhysarumField.cpp` (`makefile:184–196`).
7. **`WaterTable2` quantity layout confirmed:** `(w, hu, hv)` — `.r` = water *surface height*
   (depth requires subtracting bathymetry), `.gb` = partial discharges (`WaterTable2.h:90`,
   `SurfaceAddWaterColor.fs:171–173`). `bindBathymetryTexture(GLContextData&,TextureTracker&,bool)`
   at `WaterTable2.h:224`.
8. **No `GL_TEXTURE_2D` precedent anywhere in the codebase** — everything is
   `GL_TEXTURE_RECTANGLE_ARB` (including NPOT 640×480, `WaterTable2.cpp:522–528`). The
   adapter's `GL_TEXTURE_2D` output is new ground for the repo but proven fine by the probe.
9. **Housekeeping found along the way:** `IO::FileMonitor` registers six overlay shaders but
   **not `SurfaceAddPhysarum.fs`** (`SurfaceRenderer.cpp:727–732`) — pre-existing gap; register
   `SurfaceAddShadertoy.fs` when adding it, and consider fixing the physarum one. `CrustField`
   has **no FBO completeness check** — keep the handoff's check, it's an improvement, not a
   copied pattern. §12 registers `sandboxParams0` without declaring it in the §12 header —
   declare it or drop the registration.
10. **Redraw scheduling is a non-issue:** `frame()` unconditionally calls
    `Vrui::scheduleUpdate(now + 1/30 s)` (`Sandbox.cpp:3478`), so time-animated toys animate at
    ≥30 Hz even with still sand and no water. (This also moots the brainstorm's
    "waterless worlds need scheduled redraws" caveat, at a 30 fps floor.)

## 4. Shortlist verdicts — adapter vs direct

The structural problem: the adapter's output joins the pipeline *after* base colormap,
contours, illumination, and water have already been composited, as an opacity/luminance-keyed
overlay. It cannot read or modify `heightColorMapTexCoord`, `shockwaveCc`, `quantity.gb`, or
any in-pipeline value. (v1 channels: noise + bathymetry only; the water channel is deferred.)

| Idea | Verdict | Why | Direct cost (verified) |
|---|---|---|---|
| #3 Fistbump Reality Ripple | **DIRECT** | Must warp the base colormap lookup; `shockwaveWarp(shockwaveCc)` already does exactly this (`SurfaceRenderer.cpp:326`) — extend it | ~25 LOC, 0 new uniforms |
| #36 Domain-Warp World Dissolve | **DIRECT** | Warps/swaps the base colormap at peak distortion; overlay can add swirl but not liquefy the terrain colors | ~120 LOC, 1 uniform + pipe cmd |
| #11 Molten Flow Combing | **DIRECT** | Needs `quantity.gb` + lava gate + the in-shader water color *before* it mixes into `baseColor` — all already present in `SurfaceAddWaterColor.fs` | ~95 LOC, 0 new uniforms |
| #12 Current-Combed Kelp | **DIRECT** | Mostly additive, but needs real depth + momentum fields v1 lacks; trivial inside the water shader | ~120 LOC, 0 new uniforms |
| #24 Basalt Causeway | **DIRECT** | Per-cell basalt tint modifies terrain material; ember cracks alone could be overlay, full effect can't | ~135 LOC (new SurfaceAdd layer) |
| #29 Salt Playa | **DIRECT** | Crust must whiten dry terrain and dissolve at the shoreline before the water mix | ~125 LOC (new SurfaceAdd layer) |
| #17 Petramorph | **DIRECT** | A base-material skin by definition — replaces the flat colormap | ~160 LOC (new SurfaceAdd layer) |
| #18 Nebula Marble | **DIRECT** (adapter useful for *prototyping* the look) | Ridge/pool recoloring is a base-material remap keyed to elevation + water depth | ~170 LOC (new SurfaceAdd layer) |
| #1 Banded Iron | **CONFIG-ONLY** | It *is* a `.cpt` palette + world script; the surface shader already renders it | 0 LOC |
| #2 Prismatic Reef | **CONFIG-ONLY** | Palette + existing `colorCycle` pipe command (`Sandbox.cpp:2830`) | 0 LOC |

Bottom line: **the brainstorm's own build order (§5) stands, and none of it goes through the
adapter.** The shared plumbing the brainstorm identified (warp-amplitude uniform, LIC layer,
hex helper) lives in `SurfaceRenderer.cpp` / `SurfaceAdd*.fs`, not in an overlay pass.

## 5. What the adapter IS the right vehicle for

1. **Curated Shadertoy ports as show/attract-mode overlays** — the handoff's stated primary
   goal ("Passion" etc.), and the one thing no SurfaceAdd layer gives you. Compositing an
   emissive fractal over the terrain with `screen`/`add` blending is exactly overlay-shaped.
2. **A hot-reload prototyping bench.** `toyLoad`/`toyReload` iterates a technique (warp
   recipes, palettes, hex SDFs) in seconds against live bathymetry — vs a C++ rebuild per
   tweak. Winning looks then get ported into a SurfaceAdd layer for real pipeline coupling.
   This is a legitimate accelerator for #17/#18/#24-class work.
3. **Additive/emissive one-off effects** where "glowing layer on top" is the honest semantic:
   portal-style visuals, aurora curtains as light (not material), energy fields around
   fistbump events via `iMouse` = fist mode.
4. **v2 water channel** (layout now confirmed: bridge `w − bathymetry` into R, `hu,hv` into
   GB) unlocks flow-*reactive* overlay toys — still overlays, but responsive to real currents.

License note: Shadertoy's default is **CC BY-NC-SA 3.0** — attribution required, NC clause
matters if the sandbox is ever a paid installation. Confirm per-shader before committing any
port (handoff §25 already says this; it's the right policy).

## 6. Risk table (updated from handoff §28)

| Risk | Status after this analysis |
|---|---|
| GLSL version mismatch | **Retired for the adapter's own shaders** — probe-compiled clean, no `#version`, compat profile. Still real for arbitrary imported toys → keep the conservative preprocessor + curated-port policy |
| Uniform lockstep bugs | **Understood precisely** — −1 locations safe (§3.2); surface-side additions must keep the 39-slot count + registration/upload order in sync (§3.3) |
| Optimized-out uniforms | Safe (§3.2); array naming unverified until first array-using toy |
| Texture-coordinate flips | Unchanged — mitigate with the checkerboard debug toy at Milestone 2 |
| Performance | Unchanged — 640×480 default + frame-skip + `toy off`; benchmark per handoff §23 |
| License | Unchanged — per-shader confirmation, NC caveat above |
| New failure surface | Compile-fail path is naturally safe (keep-last-valid falls out of `Shader::link()`, §3.1) |

## 7. Recommendation

1. **Implement the shortlist directly, now** — it doesn't wait on the adapter. Order per the
   brainstorm: #3 (25 LOC, biggest wow-per-line) → #36 (shares the warp plumbing) → LIC layer
   (#11/#12, unlocks five more worlds) → #24 → #29. Ship #1/#2 as scripts any time.
2. **Build the adapter when the goal is Shadertoy ports or a prototyping bench** — it's a GO
   on its own merits, Milestones 1–4 as written (with §3 corrections), 2–4 days. Milestone 5
   (Passion) pending license check.
3. Don't build the adapter *expecting* it to render the shortlist worlds — that expectation is
   the one thing this analysis falsifies.
