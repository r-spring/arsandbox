# 03 — Independent review of the Windows rewrite plan

Card 416690, worker of orchestrator b181df, 2026-12-09. Reviews `WINDOWS-REWRITE-PLAN.md` against `01-inventory.md`,
`02-windows-landscape.md`, the code and the git history. Nothing was built or run. Web facts were checked by one Haiku
fetch agent; the OpenGL 4.6 core and GLSL 4.50 specification PDFs it downloaded were read locally (page cited).

## Verdict

The direction is sound: keep C++ and the algorithms, replace Vrui and the Kinect package with SDL3, OpenGL core, ImGui,
TOML and a camera interface. I would make the same main choice. But the plan rests on a wrong camera. The production rig
was calibrated on 2026-07-09 with a **Kinect v1**, and the plan has no Kinect v1 backend. It also underrates calibration
(the disk finder and the box-layout step are in Kreylos's package, not in this repo) and several core-profile GL changes.
The performance gate is the right idea but is not yet measurable as written. Fix those, do a straight port before the
effect redesign, and plan on **24 to 32 weeks** for the full scope, or cut scope to stay near 19 to 25.

## Findings, most severe first

### 1. The rig's camera is probably a Kinect v1, and the plan has no backend for it (Critical)

- **Plan sections:** answer item 3, §4 (table, "Skipped for now: ... Kinect v1"), §10 phase 3 gate "G3 on the rig
  (Linux, Kinect v2)", §12 question 1.
- **What is wrong:** the plan treats Kinect v2 as "today's rig". The newest evidence says otherwise:
  - Commit `085d0b4` (2026-07-09, "live-rig calibration"): "Fresh Kinect v1 (A00366A18104044A) calibration on the
    production rig: base plane -126.027 cm ... projector matrix RMS 5.2 px at 12 single-height tie points (red-crosshair
    verified live)". `8595217` (2026-07-10) recalibrated the projector matrix at 1600×1200.
  - 01 §3.6 found an installed intrinsics file for exactly that serial
    (`/usr/local/etc/Vrui-14.1/Kinect-5.1/IntrinsicParameters-A00366A18104044A.dat`) and none for the v2 serial.
  - Only the older KB says v2 (`AR-Sandbox-KnowledgeBase.md:46`, `:416`, serial `V2-070654640947`), written before
    2026-07-05.
  So 01's "intrinsics source not established" gap (01 §9.1) has a likely answer: the v1 file from `KinectUtil getCalib`.
- **Why it matters:** Kinect v1 depth is 11-bit raw disparity (invalid = 2047, which is also the synth stream's invalid
  value, 01 §3.7), turned into 3D by Kreylos's projective `depthProjection` and a per-pixel `DepthCorrection`
  (`Sandbox.cpp:1246-1262`, used by `FrameFilter.cpp:66` and `HandExtractor`). libfreenect2 does not drive a v1. With
  no v1 backend the rewrite cannot reach G3 on the current rig, and `BoxLayout.txt` and `ProjectorMatrix.dat` are only
  valid with the same depth projection.
- **Change:** make the first Phase 0 task "confirm the camera model on the rig" (USB IDs: Kinect v1 is 045E:02AE, v2
  is 045E:02C4/02D8, 02 §1.2). If it is a v1: add a Kinect v1 backend through libfreenect (dual Apache-2.0/GPL-2,
  Zadig/libusbK on Windows, 02 §1.1) that **reads Kreylos's existing `IntrinsicParameters-<serial>.dat`** (32 doubles,
  01 §3.6; the reader is GPL source in the Kinect package) so today's calibration stays valid unchanged. Re-ask §12
  question 1 with the right camera. Fix the "not yet validated on the physical projector" note in §9 G3 too: the
  07-09 and 07-10 commits record a live projector calibration (the launcher still runs without `-fpv`,
  `bin/launch-exhibit.sh:46`).

### 2. Calibration needs two tools that are not in this repo (High)

- **Plan sections:** §3 `calib/` row, §8 "First-run wizard", §10 phase 3.
- **What is missing:**
  - The tie-point capture uses `Kinect::DiskExtractor` (`CalibrateProjector.cpp:359-364`: disk radius 6 cm, margin
    1.10, flatness 1.0, at least 250 pixels, blob merge depth). It is part of the Kinect package, so it has to be
    written, not ported: blob finding in the depth image, then a 3D disk-centre fit.
  - `BoxLayout.txt` (base-plane fit plus four corner points) is made with Kreylos's `RawKinectViewer`
    (`AR-Sandbox-KnowledgeBase.md:516`; 01 §3.1: "Writer for real rigs: not in this repo"). Every new install, and
    every Femto Bolt install, needs it before projector calibration. The plan only imports the old file.
  - For Kinect v1/v2 there is also the factory-intrinsics step (`KinectUtil getCalib`), which the backend has to do itself.
- **Change:** add to Phase 3, each with its own estimate: a box-layout step (live depth view, fit the plane to a
  clicked area, click four corners, save `BoxLayout.txt` in today's format) and a disk extractor. Allow 1.5 to 2.5
  weeks for both. Keep the projector solve (the 12×12 eigen-solve, `CalibrateProjector.cpp:643-689`) in Eigen as planned.

### 3. The OpenGL core port is bigger than §7 says (High)

- **Plan sections:** §7, §10 risk row "OpenGL on Windows".
- **What is wrong or missing:**
  - **RGB32F is not a required render target in core.** OpenGL 4.6 core spec, Table 8.12 (page 209): RGB32F is marked
    colour-renderable but **not "Req. rend."**; R32F, RG32F and RGBA32F are required. The water quantity texture
    renders into RGB32F (`WaterTable2.cpp:528`, `:536`), and so does the derivative target (01 §4.2). §7's "float
    formats (R32F, RGB32F, RGBA32F) are all core" is true for sampling, not for rendering. A driver may report the
    framebuffer incomplete.
  - **Luminance formats are gone in core:** `GL_LUMINANCE`/`GL_LUMINANCE32F_ARB` at `DepthImageRenderer.cpp:76`,
    `:169` and `SurfaceRenderer.cpp:675`, and the CFL readback `glReadPixels(...,GL_LUMINANCE,GL_FLOAT)`
    (`WaterTable2.cpp:394`, 01 §4.3). The core reference pages for glReadPixels and glTexImage2D do not list
    LUMINANCE among the accepted formats.
  - **`GL_CLAMP`** wrap mode (`DepthImageRenderer.cpp:167-168`, `PropertyGridCreator.cpp:150-151`,
    `SurfaceRenderer.cpp:673-674`) becomes `GL_CLAMP_TO_EDGE`. This is from the refpage summary only, and edge
    sampling changes slightly.
  - **Quad strips in index buffers**, not only in `glBegin`: `glDrawElements(GL_QUAD_STRIP,...)` draws the depth mesh
    (`DepthImageRenderer.cpp:274`, `:308`, `:348`) and the water mesh (`WaterRenderer.cpp:189`). The plan counts only
    the 29 `glBegin` blocks.
  - **`glPushAttrib`/`glPopAttrib` ×41** (01 §1.7) have no core equivalent. Every saved and restored state has to
    be made explicit, and a missed one leaks into the next pass. The plan does not mention them.
  - **Fixed-function lighting inside shaders:** `gl_LightSource`, `gl_FrontMaterial` and `gl_LightModel` in
    `WaterRenderingShader.vs:36-102` and in the generated surface shader (`SurfaceRenderer.cpp:248-273`, light
    functions from `GLLightTracker`). The light is Vrui's viewer headlight: the fixed "sun" is disabled with `#if 0`
    (`Sandbox.cpp:1732-1739`). The plan only says "matrices come in as uniforms". Hill shading (`-uhs`) and the water
    surface (`-rws`) need an explicit light that copies the headlight. The exhibit runs without shading
    (`bin/launch-exhibit.sh:7`), so this is less urgent but still in scope.
  - **The main shader is generated in C++:** `SurfaceRenderer.cpp:150-502` puts the surface program together from
    strings plus 8 files. It is not counted in "35 core + 13 toys, about 4,500 lines", and it is the hardest shader
    to port and compare.
  - **Resolved, not a risk:** rectangle textures in core. The GLSL 4.50 spec defines `texture(gsampler2DRect, vec2)`
    and `texelFetch(gsampler2DRect, ivec2)`, and the GL 4.6 core spec accepts `TEXTURE_RECTANGLE`. Both were read in
    the spec PDFs. Keeping rectangle textures and pixel addressing is correct. Driver bugs are still possible, but the
    specification question in §7 and 02 §2.2 is settled.
- **Change:** switch RGB32F targets to RGBA32F (33% more memory traffic on those textures, so measure it in G1) or
  test framebuffer completeness per vendor in the Phase 1 spike. Make the spike cover exactly these points: an RGB32F
  or RGBA32F render target with MRT, rectangle sampling, one quad-strip mesh turned into a triangle strip, and a
  `GL_RED` readback. Add the light model and the push/pop clean-up to Phase 2 (about 1 extra week).

### 4. The plan does not copy the projection the exhibit uses today (High)

- **Plan sections:** §3 `app/`, §9 G1 screenshots.
- **What is missing:** neither the exhibit launcher (`bin/launch-exhibit.sh:46`) nor the synth harness
  (`tools/run-synth.sh:220`, 01 §2.2) passes `-fpv`. What is projected today is Vrui's viewer/screen projection
  (window 1600×1200, screen 24×18, `etc/vrui-app-SARndbox.cfg:17-21`), with the box centred by `resetNavigation`
  (`Sandbox.cpp:5118-5130`). With `-fpv` it is the projector matrix times the inverse model-view
  (`Sandbox.cpp:5005-5014`). The plan only describes the projector-matrix path. So G0 screenshots taken "as is" cannot
  be compared with the new build, and mouse picking for the water and sculpt tools needs one of the two transforms.
- **Change:** take the G0 and G1 screenshots with `-fpv` and the same `ProjectorMatrix.dat` in both builds. Have
  Robert decide whether the exhibit should run with `-fpv` now that a matrix exists (`8595217`). If yes, drop the
  Vrui-view mode from the rewrite.

### 5. The performance gate is the right idea but cannot be measured as written (High; explicit assessment)

- **Plan sections:** answer item 5, §9 G0 to G3, §6 "CFL readback" row.
- **Assessment:** gating on a recorded baseline, on the same machine, with median and p95, is correct and much better
  than "should be the same". These problems need fixing before G0 is recorded:
  1. **CPU is not measured.** §9 says "the heavy work is GPU fragment passes", but no CPU measurement exists
     (01 §7: "CPU use of FrameFilter / HandExtractor / PhysarumSim / AbyssGame" not measured). PhysarumSim moves 80,000
     agents on the CPU every frame (`Sandbox.cpp:935`) and uploads an RGBA32F texture every frame (01 §4.4). MSVC and
     GCC can differ here. G0 must also record CPU time per `frame()` stage and per filter/hand thread frame.
  2. **The sub-step count depends on frame time.** `totalTimeStep = getFrameTime()*waterSpeed` (`Sandbox.cpp:4839`), so
     with vsync off a faster build runs fewer water sub-steps per frame. Frame time and steps per frame then measure
     each other. Report GPU time **per water sub-step** and run the benchmark with a fixed simulation time step in
     both builds.
  3. **Pixel comparison needs determinism the current build lacks.** A fixed time step and seeded randomness mean
     changing the old build. That is more than "a small instrumentation patch", so say so and budget it. Limit pixel
     comparison to terrain, colour map, contours and water at frame N. Reaction-diffusion, Physarum and the abyss game
     are chaotic, so "G1 with all effects" (phase 4) has to be a statistic plus a side-by-side visual check, not a
     per-pixel test.
  4. **The renderer is unclear.** The KB says the rig renders on a Mesa iGPU, while `etc/vrui-app-SARndbox.cfg:17`
     says "NVIDIA HDMI". G0 must log `GL_RENDERER`/`GL_VERSION` and the compositor. Timer queries in the Vrui build need
     `ARB_timer_query` loaded by hand.
  5. **The "no dropped frames" rule in G3 cannot pass:** the triple buffer drops frames by design (01 §5.1). Define it as
     "camera frames processed / frames delivered ≥ 99%", counted in both builds.
  6. **G2 has no latency check.** Windows GL in a borderless window goes through the desktop compositor and may add a
     frame. That is an inference, not verified. Repeat the phone-camera latency test on Windows in G2. "Within 10% on
     the same hardware" also means the reference PC has to dual-boot; say so in §12 question 5.
  7. **The asynchronous CFL readback is a behaviour change, not only an optimization.** Today the first sub-step
     measures a fresh stable step and later sub-steps run at 0.8× of it (01 §5.3). A one-frame-old value can be too
     large after a sudden `addWater`. Keep today's synchronous first measurement for G1, and offer the asynchronous
     path as an option checked separately for stability.
  Also fix the run protocol: number of runs, frames per run (for example 3 × 3,000 after the 150-frame skip), the same
  window size and the same water grid.

### 6. Subsystems and duties the plan does not account for (Medium)

Checked against 01 §2 to §6. Each needs a line in §3 or §10, even if the answer is "dropped":
- **PropertyGridCreator** (566 lines with its header, 01 §8.3): the roughness and absorption grids, event tools 1 and 2
  (`t`/`y`, 01 §2.4), the menu's Load/Save Grid Properties, and **libtiff** (`PropertyGridCreator.cpp:39`,
  `:395-404`). Not mentioned anywhere in the plan (no match for PropertyGrid, TIFF or roughness). Port it with another
  float format, or drop it if the exhibit does not use it.
- **The `-p host[:port]` KinectServer network source** (`Sandbox.cpp:1207-1233`): not mentioned. Drop it consciously.
- **The script cycles:** `toy-next`, `toy-off`, `ecosystem-cycle` (4 presets), `reaction-cycle` and the 5 `toy-<name>`
  scripts, bound to keys 7 8 9 0 g h j k l through `ScriptExecutorTool` (01 §2.4, §2.5). §5.5 replaces only world
  next/previous. Make each cycle a built-in action in `input.toml`.
- **Launcher duties** (`bin/launch-exhibit.sh`, 01 §2.5): single instance (`lsof` guard), the start-up world
  (`coral-lagoon.sh`), log files, cursor hiding (`mouseIdleTimeout 5`), screen-saver inhibit (`Sandbox.cpp:1790`). On a
  Windows exhibit PC also: start at login, and keep sleep and Windows Update restarts off during opening hours. Add
  these to Phase 5. The TCP port bind gives single instance for free.
- **`bin/capture-buttons.py`:** the Controls page should show raw button numbers, because the real numbers are still
  uncaptured (01 §2.6).
- **Operator window:** say whether it also renders the sandbox. A second full render costs GPU time and affects G1.

### 7. Phase 4 does a redesign and a port at the same time (Medium)

- **Plan sections:** §5.2, §10 phase 4.
- **What is wrong:** "Effects as modules" and "adding an effect touches no other file" ignore that the effects are
  coupled: `physarumCrustSuppress`, `rdTrailFeed`/`rdGraze` (Physarum feeds reaction-diffusion), slime suppressing
  crust, and the abyss and egg logic reading water and bathymetry readbacks (01 §2.1 rows 4449-4607, §4.4). If parity
  fails in a phase that also changed the architecture, the cause is hard to find.
- **Change:** port the effects first in today's fixed order, but set uniforms **by name** (that alone removes the
  ordered-uniform fragility, KB §11). Pass G1 with all effects, then generalize to an effect stack. Couplings become
  declared inputs of a module, not "no other file".

### 8. Worlds can stay command lists; no new schema is needed (Medium; simplicity)

- **Plan sections:** §5.1 `worlds/<name>.toml`, §5.3.
- **Why:** each of the 18 world scripts is already a list of control commands (01 §2.5). A world file that is the
  same command lines, run by the app itself, needs no schema, no converter and no second vocabulary. Playlists stay
  lists of names. "Save as world" writes the current values as commands. Keep TOML for `rig.toml` and `input.toml`.
- **Related:** `set water.maxSteps` next to `waterMaxSteps` gives two names for one value. Name registry entries
  after today's command or cfg key, and keep `set`/`get` for keys that have no command.

### 9. Camera backend scope and the Femto Bolt recommendation (Medium)

- **Plan sections:** §4, §10 phase 3.
- **Assessment:** recommending the Femto Bolt for new Windows installs is reasonable on 02 §1.4 (current, maintained
  SDK, MIT, factory calibration). Its NFOV unbinned range of 0.5 to 3.86 m (Orbbec Femto Bolt product page, read
  2026-12-09) suits a camera mounted about 1.3 m above the sand (base plane -126 cm, commit `085d0b4`). Open points:
  - Femto Bolt depth is computed on the host ("Processing: Host computer", same page). Whether Orbbec SDK v2 does
    this with a closed depth-engine library that needs the GPU was **not verified**. The Azure Kinect depth engine
    was proprietary ("not licensed under MIT as it contains proprietary code",
    https://github.com/microsoft/Azure-Kinect-Sensor-SDK/blob/develop/docs/depthengine.md), and Azure Kinect needed
    OpenGL 4.4 or DirectX 11. If Orbbec works the same way, it costs GPU time and raises the same licence question as
    the Kinect SDK. Check this before making it the recommendation.
  - libfreenect2 decodes depth on the host through CPU, OpenGL 3.1, OpenCL or CUDA pipelines
    (https://raw.githubusercontent.com/OpenKinect/libfreenect2/master/include/libfreenect2/packet_pipeline.h, README).
    The OpenGL pipeline makes its own context, and the CPU pipeline's cost is unmeasured. Its default bilateral and
    edge-aware filters are on (`libfreenect2.hpp` Config: 0.5 m, 4.5 m, true, true). It outputs float millimetres,
    while FrameFilter thresholds (`maxVariance` 2, `hysteresis` 0.1, 01 §2.3) are in Kreylos's raw units. So
    "a backend per SDK" also means a unit conversion and a filter retune per camera.
  - **RealSense:** nobody asked for it, it is changing owner (02 §1.5), and it is a stereo sensor. Drop it from the
    first release; the interface keeps the door open.

### 10. A plain-text TCP channel can be driven by a web page (Medium-low)

- **Plan sections:** §3 `control/`, §5.5.
- **What is wrong:** a line protocol on `127.0.0.1` executes every line it receives. A web page can
  `fetch('http://127.0.0.1:<port>', {method:'POST', body:'worldReset\nwaterClear\n'})`, and the body lines arrive as
  commands. This is my inference and was not tested; current browser private-network rules may block some cases. The
  FIFO is protected by file permissions today.
- **Change:** close the connection when the first line looks like HTTP (starts with `GET `/`POST ` or contains
  ` HTTP/1.`), or require a token read from a file in the user's profile. A few lines either way.

### 11. Numbers and stale statements to correct (Low)

- §3 `core/` "about 8,000 lines": the files listed add up to 6,762 lines (01 §8.3), or 7,409 with
  Shader/ShaderHelper/TextureTracker, which the plan puts in `gpu/`.
- §3 `config/` "`etc/SARndbox.cfg` (143 keys)": 143 is the number of keys the **code** reads. The shipped file sets
  fewer: 45 keys never appear in it (01 §2.3).
- §10 "about 24,000 lines of the exhibit app": that figure (01 §1.1) includes RemoteServer and the compressors, which
  the estimate excludes. "About 7,500 plain C++" uses 01's include test, which counts some codec headers.
- §9 G3 and §1: "has not yet been validated on the physical projector" is stale (finding 1).
- §11: if a Kinect v1 backend is added, libfreenect is dual Apache-2.0/GPL-2 (02 §1.1), so the GPLv3 reasoning holds.
  The Orbbec EULA covers "a proprietary extension library" (02 §1.6 EULA file): check what the zip would ship.

### 12. Things that could be dropped or deferred (Low; simplicity)

- **Render scale and the Low/Default/High presets (§6):** not needed for parity. Defer until a slow GPU asks for them.
- **`sandboxctl` as a second executable:** `sandbox.exe --send "<line>"` does the same with one target.
- **Screenshot tests in Windows CI** need a software GL (Mesa llvmpipe) shipped on the runner. Run them on Linux CI
  only, and build-only plus unit tests on Windows.
- **Overlay or second window:** build one first (§12 question 3), not both.
- **Remote streaming:** already excluded from the estimate. If dropped, `SARndboxClient` goes too.

## Effort estimate (explicit assessment)

The plan says 19 to 25 weeks for one developer with coding agents. Against the sizes in 01 §8, the volume is fine:
about 14,000 lines of upstream C++ mostly kept, the 5,252-line `Sandbox.cpp` rewritten, 3,348 lines of core shaders
plus the generated surface shader, and 2,504 lines of `bin/` scripts replaced. Coding agents speed up that part. What
they do not speed up is rig time, parity debugging and testing on three GPU vendors, and the plan gives those no
buffer. The estimate leaves out:

| Missing item | Finding | Rough addition |
|---|---|---|
| Kinect v1 backend reading Kreylos's intrinsics file (if the rig is v1) | 1 | 1-2 weeks |
| Disk extractor and box-layout step | 2 | 1.5-2.5 weeks |
| Core-GL extras: lighting, push/pop attributes, quad strips, formats | 3 | about 1 week |
| Deterministic mode in the old build, CPU timing in G0 | 5 | about 1 week |
| PropertyGridCreator, script cycles, launcher/kiosk duties | 6 | 1-1.5 weeks |
| Contingency for rig and vendor-hardware time | — | 10-15% |

Phase 3 is the most underestimated: three vendor backends, the wizard, hands and rain, and the first rig gate in 3 to 4
weeks. **My estimate is 24 to 32 weeks for the scope as written.** To stay near 19 to 25 weeks, cut RealSense, ship
Orbbec only once Robert picks the camera, defer the effect-stack generalization (finding 7) and the §6 extras
(finding 12), and decide early on PropertyGridCreator and remote streaming. All of these are estimates, like the plan's.

## Choices I checked and would keep

- **Stack:** C++20, CMake + vcpkg, SDL3, OpenGL core, Dear ImGui, toml++. Every library except the camera SDKs has a
  vcpkg port (02 §4.1). The reasons for rejecting Vrui-on-Windows, WSL2, game engines, Rust/wgpu and Vulkan/D3D match
  02 §2.3, §6.1 and §6.2. OpenGL 4.6 versus a lower floor makes no practical difference for these GPUs.
- **Rectangle textures and pixel addressing kept:** confirmed in the specifications (finding 3, last bullet).
- **Control over localhost TCP rather than a named pipe:** right, given the named-pipe DACL notes in 02 §5 (with the
  fix in finding 10).
- **Raw joystick buttons rather than SDL gamepad mappings** for the DragonRise encoder (02 §5).
- **`NvOptimusEnablement` / `AmdPowerXpressRequestHighPerformance` in the exe** (02 §2.4).
- **Threads and frame order** kept as in 01 §5.1 to §5.4. Shader hot reload watching a folder.
- **GPLv3 release:** 80 of 84 root files carry "any later version"; the 4 without a header are exactly
  `AbyssSpriteDefs.*` and `EggTriggers.*` (checked with grep), as §10 and §11 say.
- **Numbers checked against 01 and the code:** 28,120 C++ lines; 75 dispatcher branches and 77 command names; 33 flags;
  `frame()` 2,380 lines; `Sandbox.cpp` + `.h` 5,740; 35 core shaders + 13 toys; 29 `glBegin`, 71 matrix-stack calls,
  72 EXT calls; effects ≈ 4,107 and games 4,450 lines (sums from 01 §8.3). The toys use `texture2D` (all 13 files), so
  a `#define` in the toy wrapper keeps them working under `#version 450`.
- **The exhibit stays on the current build until the gates pass,** and phases each end in a running program.

## Not verified

- **Which camera is on the rig now.** The repo evidence conflicts (finding 1); it needs a look at the USB IDs on the
  rig. I did not touch the rig.
- **Whether real Intel, AMD and NVIDIA Windows drivers can render to RGB32F.** The spec only says it is not required.
- `GL_CLAMP` and `GL_QUADS`/`GL_QUAD_STRIP` removal: known from the spec's deprecation model and refpage summaries; the
  deprecated-features appendix itself was not read.
- Whether the Orbbec SDK v2 depth path for Femto Bolt is closed-source and needs the GPU.
- Extra latency from the Windows compositor for OpenGL, and whether today's browsers block the cross-protocol
  case in finding 10.
- The libfreenect2 CPU pipeline speed (no source gives numbers).
- All effort figures, mine and the plan's.
