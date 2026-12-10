# Rewriting the AR Sandbox so it runs simply on Windows

Plan for a full rewrite of this fork (Kreylos's SARndbox 5.1 plus the fork's additions), 2026-12-09, revised the same
day after the independent review. The goal: someone can install and run it on Windows without building Linux
toolkits, it runs as fast as today, and it has more ways to customize and tune it. Linux keeps working from the same
code.

Evidence it rests on (all in this folder):
- `01-inventory.md`: what the current code depends on and what must survive, with file:line references (card 6616fb).
- `02-windows-landscape.md`: cameras, graphics, UI, packaging and licences on Windows in December 2026, with
  sources (card 1c561b).
- `03-review.md`: an independent review of the first version of this plan (card 416690). Every finding is taken up
  below; the table at the end says where.
- Card 91548b (Robert's own) on Rust: a Rust port is a rewrite with little gain, because the heavy work runs on the
  GPU.

## The answer in short

1. **Keep C++ and keep the algorithms; replace only what ties the app to Linux.** That is Vrui (app loop, windows,
   input, tool plug-ins, menus, config files, threads), Kreylos's Kinect package (camera drivers, intrinsics, depth
   correction, stream files, calibration helpers), and the app's own FIFO control pipe and shell scripts. Kreylos
   supports neither Windows nor virtual machines. The water simulation, depth filter, terrain shading and every fork
   effect are ported, not redesigned.
2. **New base:** one C++20 program built with CMake + vcpkg, using SDL3 (windows, displays, keyboard, arcade
   buttons), OpenGL 4.6 core profile (the same GPU passes; shaders updated to GLSL 4.50) and Dear ImGui (tuning
   panel). The same source builds with MSVC on Windows and GCC/Clang on Linux.
3. **Cameras behind one small interface.** The rig was calibrated on 2026-07-09 with a **Kinect v1** (commit
   `085d0b4`), so the first backends are: recorded and synthetic streams, Kinect v1 through libfreenect reading
   Kreylos's existing intrinsics file (today's calibration stays valid), and the Orbbec SDK v2 for a camera that is
   still sold new (Femto Bolt). Kinect v2 through libfreenect2 comes next; RealSense only if someone asks.
4. **Customization becomes data, not code:** a settings file per rig, worlds as lists of the same control commands
   the scripts send today (run by the app itself), every tunable value declared once (that declaration gives it a
   slider, a config key and a control command), and a live tuning panel that can save a world.
5. **Same performance is a gate, not a hope.** No GPU or CPU timing exists today: the only number on record (3.2 ms)
   is CPU submit time. Step one adds timers and a deterministic benchmark mode to the current build and records a
   baseline; the rewrite must match it within 10% on the same machine before it replaces anything, then on Windows.
6. **Effort:** roughly 24 to 32 weeks (6 to 8 months) for one developer working with coding agents (estimate, §10).
   The exhibit keeps running on the current build until the new one passes every gate on the rig.

Not chosen: porting Vrui to Windows, WSL2, a game engine (Unity, Godot), Rust with wgpu, Vulkan or Direct3D (§2).

## 1. What stops Windows today

From `01-inventory.md` unless marked:

- **Almost everything touches a Linux-only library.** Of 28,120 C++ lines, 20,659 include a Vrui, Kinect or other
  Kreylos-library header; about 7,500 are plain C++ (the abyss game, nav field, Physarum simulation, fist-bump, hand
  tracker, shockwaves, eggs, blob finder) (01 §0, §8.2).
- **Vrui owns the program:** `main()`, the frame loop, the X11/GLX window, the viewer projection the exhibit uses
  today, keyboard and mouse, the tool plug-ins (water tools, sculpting), the 12 key-bound event tools, the
  `ScriptExecutorTool` key bindings, the GLMotif menu and water dialog, the config format, threads and sockets
  (01 §1.3-1.8, §2.4).
- **The Kinect package** opens the camera, supplies intrinsics and per-pixel depth correction, reads and writes
  stream files, and provides the disk finder for `CalibrateProjector`. The tool that writes `BoxLayout.txt`
  (`RawKinectViewer`) is also Kreylos's, outside this repo (01 §1.8, §3.1, §3.6, §3.7; 03 finding 2).
- **The app's own Linux code:** the control pipe is a POSIX FIFO read inside `Sandbox::frame()` (77 commands in one
  2,380-line function); world changes run shell scripts through `system("... &")`; `strcasecmp` and
  `__PRETTY_FUNCTION__` need MSVC equivalents; the roughness/absorption grids are saved with libtiff (01 §1.9, §3.9,
  §6).
- **The glue is Linux shell and Python:** 18 world scripts, next/previous/toy/cycle scripts keeping state in `/tmp`,
  a launcher that uses `lsof`, `xrandr` and `zenity`, and a 1,085-line arcade daemon reading `/dev/input/js0`
  (01 §2.5, §2.6).
- **The GPU code is legacy OpenGL:** no `#version` in any of the 35 core shaders or 13 toys, a surface shader
  generated in C++ from strings, texture rectangles, `gl_FragColor`, fixed-function lighting inside shaders, the
  matrix stack (71 calls), immediate mode (29 `glBegin`), quad strips, 41 `glPushAttrib`/`glPopAttrib`, luminance
  formats, `GL_CLAMP` and EXT framebuffer objects (72 calls) (01 §1.7, §4; 03 finding 3).

## 2. Options considered

| Option | Verdict | Why |
|---|---|---|
| Port Vrui and the Kinect package to Windows | No | Vrui is a full VR toolkit and the app uses a small part of it; Kreylos does not support Windows (02 §6.1), so every upstream release would need re-porting. More work than replacing the part used. |
| Run today's build in WSL2 | No | Kreylos: it does not run in a VM (02 §6.1); the Kinect needs USB isochronous transfer through USB passthrough; GPU goes through a translation layer. Not "simple". |
| Unity / Godot / openFrameworks | No | The existing Windows sandboxes chose these, all on Kinect v1/v2 and all stale since 2017-2019 (02 §6.2). Water and effects are custom GPU passes either way, cameras still need native SDK code, Unity's licence does not fit a GPL codebase, and an engine is a large runtime for a full-screen terrain renderer. |
| Rust + wgpu | No | Card 91548b: little gain. Camera SDKs are C/C++, and naga reads GLSL only from 4.40 (02 §2.3), so all shaders would be rewritten in WGSL anyway. |
| Vulkan or Direct3D 11/12 | Not now | No measured need, much more code (pipelines, descriptors, HLSL), and D3D is Windows-only. Shaders in GLSL 4.50 keep a later SPIR-V route open. |
| **C++20, SDL3, OpenGL 4.6 core, Dear ImGui, CMake + vcpkg** | **Yes** | Removes every Linux-only dependency with the least new code, keeps the shader maths, keeps Linux, and every library is in vcpkg except the camera SDKs (02 §4.1). The review reached the same choice (03, "Choices I checked"). |

## 3. Target architecture

One executable, `sandbox` (`sandbox --send "<command>"` replaces the `bin/sarnd` helper). One folder per module:

| New module | Replaces (01 reference) | Content |
|---|---|---|
| `app/` | Vrui Application and frame loop, `Sandbox.cpp` (5,740 lines with header), launcher duties | SDL3 main loop in the same order as today's `frame()` then `display()` (01 §5.2-5.3). Projector window borderless full screen on a chosen display, drawn with the projector matrix (§7.1). Single instance (the control port bind), start-up world, log file, cursor hiding, screen-saver inhibit. |
| `config/` | Vrui `ConfigurationFile`, `etc/SARndbox.cfg`, 33 command-line flags | TOML (toml++) for `rig.toml` and `input.toml`; the parameter registry (§5.3). The code reads 143 keys and the shipped file sets 98 of them; defaults come from the **shipped cfg** where it and the code differ (01 §0.5, §2.3). |
| `control/` | FIFO and the 75-branch dispatcher in `frame()` | Line protocol on `127.0.0.1` TCP; the 77 command names stay; a command table instead of an if-chain; replies (`ok`, errors, values). A connection whose first line looks like HTTP is closed, so a web page cannot send commands (03 finding 10). |
| `input/` | Vrui event tools and tool classes, `ScriptExecutorTool` bindings, `bin/arcade-buttons.py` | Keyboard, mouse and joystick through SDL3, mapped to named actions in `input.toml`. The script cycles (toy next/off, the 5 toys, ecosystem and reaction cycles, world next/previous) become built-in actions. Spring-loaded water buttons and whale steering move from the daemon into the app. |
| `camera/` | Kinect `DirectFrameSource`, `FileFrameSource` | `DepthSource` interface: open, start, newest frame, intrinsics, depth correction, units. Backends per §4. `tools/synth-kinect.cpp` scenes built in. The `-p` KinectServer network source is dropped. |
| `calib/` | `CalibrateProjector` (948 lines), Kinect `DiskExtractor`, `RawKinectViewer`'s box-layout step | Calibration inside the app: (1) box layout: live depth view, fit the base plane to a clicked area, click four corners, save `BoxLayout.txt` in today's format; (2) projector: crosshairs, disk finder (blob in depth, 3D disk-centre fit), the same 12×12 eigen-solve in Eigen, save `ProjectorMatrix.dat` in today's format. Existing files import unchanged (01 §3.1-3.2). |
| `core/` | FrameFilter, HandExtractor, FindBlobs, DepthImageRenderer, ElevationColorMap, SurfaceRenderer, WaterTable2, WaterRenderer, the three tools (6,762 lines) | Kreylos's algorithms, with Vrui types swapped for glm/Eigen and `std::thread`/`std::atomic`. |
| `gpu/` | `Shader`, `ShaderHelper`, `TextureTracker` (647 lines), `GLObject`/`GLContextData`, GL wrappers | Shader program with uniforms set by name, texture and framebuffer helpers, a full-screen quad and grid-mesh helper, GPU timer queries. One GL context, so no per-context data machinery. |
| `effects/` | CrustField, ReactionField, PhysarumField/Sim, ShadertoyAdapter, Shockwave, HandTracker, FistBumpDetector (about 4,100 lines) | Ported first in today's fixed order with named uniforms; turned into an effect stack only after parity (§5.2). |
| `games/` | AbyssGame, NavField, AbyssSpriteAtlas/Defs, EggTriggers (about 4,450 lines) | Logic ported as is; sprite UVs read from the existing `atlas.json` instead of compiled-in tables (01 §3.5). |
| `grids/` | PropertyGridCreator (566 lines), libtiff | Roughness and absorption grids and their Load/Save, if the exhibit uses them (§12); TIFF through vcpkg's `tiff` port, same file layout. |
| `ui/` | GLMotif main menu and water dialog, GLFont world label | Dear ImGui panel (§5.4); the world label drawn with an ImGui or stb_truetype font. |
| `remote/` (optional) | RemoteServer/Client, SARndboxClient, compressors (4,900 lines, upstream) | Only if still used (§12); not in the estimate. The wire format and codecs are plain C++ (01 §3.8). |

Threads stay as today (01 §5.1): camera SDK thread → filter thread → latest-frame triple buffer → main thread; a
hand-extraction thread beside the filter. A triple buffer is about 50 lines with `std::atomic`. All GL work stays
on the main thread, and the per-frame order stays deterministic because commands, readbacks and tools assume it
(01 §5.4).

## 4. Cameras

| Backend | Why | Windows steps for the user | Licence | Release |
|---|---|---|---|---|
| File playback + synthetic | No hardware needed: tests, CI, demos | none | ours | first |
| Kinect v1 via libfreenect | Today's rig (calibrated 2026-07-09, serial A00366A18104044A) | Zadig: switch the driver to libusbK once | Apache-2.0 / GPL-2 (02 §1.1) | first |
| Orbbec SDK v2: Femto Bolt / Mega, Gemini 330 | Sold new; Femto Bolt is Orbbec's Azure Kinect replacement; SDK v2.10.6 (2026-09) | Orbbec installer, one metadata script as admin | MIT, plus an EULA for a proprietary extension (02 §1.6) | first, after the check below |
| Kinect v2 via libfreenect2 | Many existing sandboxes | Zadig as above; needs an Intel or NEC USB 3 controller | Apache-2.0 / GPL-2 (text unread, 02 §1.2) | second |
| Intel RealSense | Nobody asked; owner changing; stereo sensor (02 §1.5) | | Apache-2.0 | only on request |

- **Phase 0 confirms the camera on the rig** from its USB IDs (Kinect v1 045E:02AE, Kinect v2 045E:02C4/02D8). The
  knowledge base says v2, the newest commits say v1 (03 finding 1).
- **Kinect v1 keeps today's calibration.** Its depth is 11-bit raw disparity; Kreylos's package turns it into 3D with
  a projection and a per-pixel depth correction, from `IntrinsicParameters-<serial>.dat` (32 doubles, installed for
  this serial, 01 §3.6). The backend reads that file with the same maths (the reader is GPL source in the Kinect
  package), so `BoxLayout.txt` and `ProjectorMatrix.dat` stay valid. A new Kinect v1 without that file needs a
  factory-intrinsics step like `KinectUtil getCalib`.
- **Recommended camera for a new Windows install: Orbbec Femto Bolt,** if one check passes first: whether the Orbbec
  SDK v2 computes Femto Bolt depth on the host with a closed library that needs the GPU, as Azure Kinect's depth
  engine did (03 finding 9). If it does, that costs GPU time and needs the same licence look as the Kinect SDK. Its
  depth range (0.5 to 3.86 m) suits a camera about 1.3 m above the sand.
- **Units and filters per camera:** FrameFilter thresholds are in Kreylos's raw units, while libfreenect2 gives float
  millimetres with its own filters switched on. Each backend states its units, and each camera gets its own tested
  filter defaults in `rig.toml`.
- **Stream files:** the playback backend reads today's `.depth` streams (01 §3.7; part of the format is defined
  inside the Kinect library, and the writer in `tools/synth-kinect.cpp` shows most of it). If the rest cannot be
  recovered, recordings are made again in a simple new format.
- **Skipped:** Microsoft Kinect SDK 1.8 and 2.0 (proprietary, list Windows 7/8 only, EULA may conflict with the GPL,
  02 §6.3), Azure Kinect (end of life).
- **Build:** libfreenect2 is not in vcpkg and unmaintained since 2020, so it comes in as an overlay port pinned to
  v0.2.1; libfreenect likewise if vcpkg lacks it; the Orbbec SDK through `find_package(OrbbecSDK)`. Each backend is a
  CMake option, so a build without a vendor SDK still compiles.

## 5. Customization

### 5.1 Settings as data

- `rig.toml`: camera backend and serial, camera filter settings, projector display, calibration files, box size,
  scale. One per sandbox.
- **Worlds stay lists of control commands.** Each of the 18 world scripts is already a sequence of pipe commands
  (01 §2.5). A world becomes `worlds/<name>.txt` with the same lines, run by the app itself: no new schema, no
  converter, one vocabulary (03 finding 8). Playlists are lists of world names; auto-cycle reads a playlist instead
  of running a script through `system()`. "Save as world" writes the current values as commands.
- `input.toml`: keys, mouse buttons and arcade buttons to actions. Replaces the per-user Vrui config, which lives
  outside the repo, holds absolute paths and rebinds keys silently when the registration order changes (01 §2.4).
- Existing `.cpt` colour maps are read unchanged (01 §3.3).
- Every file is optional: built-in defaults run a plain sandbox with no config at all.

### 5.2 Effects: port first, generalize after parity

The effects are coupled: Physarum feeds and grazes reaction-diffusion, slime suppresses crust, and the abyss and
egg logic read water and bathymetry readbacks (01 §2.1, §4.4). Porting and redesigning at the same time would make
a parity failure hard to trace (03 finding 7). So:

1. **Port** every effect in today's fixed order, with one change: uniforms are set **by name**. That alone removes
   the silent ordered-uniform mismatch (KB §7).
2. **After G1 passes with all effects,** turn them into an effect stack: each effect declares its GLSL snippet,
   textures, parameters, update step and the inputs it reads (elevation, water depth and flow, hands, other
   effects). A world then picks its stack, and a new effect is one module plus its declared inputs.
3. The Shadertoy adapter becomes the generic "user shader" effect: drop a `.glsl` file into `effects/user/` and it
   appears in the panel.

### 5.3 One parameter declaration, four uses

Each tunable value is declared once: name, type, range, default, unit, and whether it scales with the sandbox
(today's `sf = scale/100` rule, KB §7). **The name is today's command or cfg key** (`waterMaxSteps`, not a new
spelling). From that one declaration it gets:

1. a key in the config files,
2. a slider or toggle in the tuning panel,
3. a control command: today's command where one exists, `set <name> <value>` / `get <name>` for the rest,
4. validation: values are clamped to the range, with a warning in the log.

This gives "more options" without writing UI or parsing code per option, and removes the code-versus-cfg default
drift (01 §0.5).

### 5.4 Tuning panel

- Dear ImGui. Build one form first: an overlay on the projector toggled by a key, or a second window on an
  operator monitor (§12). A second window that also draws the sandbox costs a second render.
- Pages: Camera (live depth view, filter settings), Calibration (box layout, projector), World (colour map, effects,
  parameters, save as world), Water (today's water dialog), Grids (if kept), Performance (§6), Controls (input
  mapping, with live raw button numbers, since the arcade numbers were never captured, 01 §2.6).
- Shader hot reload watches the shader folder, so it fires on editor saves that write a new file and rename it, and
  it covers the Physarum shader that today's watch misses (01 §2.7).

### 5.5 Control and scripting

- The 77 command words stay, on `127.0.0.1:<port>` TCP, loopback only, HTTP-looking connections closed (§3). Any
  language can send a line. New commands `world <name>`, `nextWorld` and `prevWorld` replace the helper scripts, so
  `sandbox --send "nextWorld"` does what `bin/next-world.sh` does today.
- Gone: the FIFO keep-alive, the 1,023-bytes-per-frame read and the 0.12 s sleeps in scripts (01 §2.1).
- The arcade daemon goes away: SDL3 reads the encoder as a joystick, and `input.toml` maps raw button numbers (not
  SDL gamepad mappings, because DragonRise encoders share IDs with other devices, 02 §5).

## 6. Optimization options

In `rig.toml` and on the Performance page:

| Option | Today | Effect |
|---|---|---|
| Water grid resolution | `-wts`, default 640×480 | The biggest GPU cost lever. |
| Water max steps, CFL amortization | `waterMaxSteps`, `waterAmortizeCfl` | Kept as they are. |
| CFL readback | blocking 1×1 `glReadPixels` on the first sub-step | Default unchanged. Option: asynchronous readback one frame late, which removes the stall but can allow a too-large step right after a sudden `addWater`; tested for stability on its own before anyone turns it on (03 finding 5.7). |
| Grid readbacks for game logic | blocking `glGetTexImage` of water, snow, crust, reaction | Asynchronous through pixel buffers; the logic already reads them one frame late (01 §4.4). |
| Depth averaging, hole filling | `-nas` 30 slots | Latency against noise. |
| Effects on or off per world | cfg flags | Turn costly effects off per world. |
| Vsync, simulation rate | set by Vrui | Simulation rate independent of the display rate. |
| GPU choice on laptops | not possible (KB §4h: the RTX sits idle) | `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` exports in the exe (02 §2.4). |
| Timing | none (01 §4.5, §7) | GPU timer queries per pass and CPU time per stage and per thread, shown live; `--bench` prints today's `BENCH` line plus both. |

Deferred until a measurement or a slow GPU asks for them (03 finding 12): quality presets, render scale, a
compute-shader water path, half-float textures, SIMD in the depth filter.

## 7. Graphics port

### 7.1 Projection

The exhibit today runs **without** `-fpv`: it shows Vrui's viewer projection of a 24×18 screen, with the box centred
by `resetNavigation`, not the calibrated projector matrix (01 §2.2; 03 finding 4). A projector matrix exists since
2026-07-10 (commit `8595217`). The rewrite draws with the projector matrix only, so Phase 0 switches the current
exhibit to `-fpv` first (Robert's decision, §12) and every comparison uses `-fpv` and the same `ProjectorMatrix.dat`
in both builds. Mouse picking for the water and sculpt tools inverts the same matrix.

### 7.2 Shaders

- **Target:** OpenGL 4.6 core profile, GLSL 4.50.
- **Rectangle textures stay.** The GLSL 4.50 and GL 4.6 core specifications define `sampler2DRect`,
  `texture(sampler2DRect, vec2)` and `texelFetch` on them (03 finding 3, read in the spec PDFs), so pixel addressing
  and every coordinate stay as they are.
- **Per shader (35 core + 13 toys, about 4,500 lines):** `#version 450`; `varying`/`attribute` become `in`/`out`;
  `texture2DRect` becomes `texture`; `gl_FragColor`/`gl_FragData` become declared outputs; matrices and the light come
  in as uniforms. The toys use `texture2D` in all 13 files, so a `#define` in the toy wrapper keeps them working.
- **The generated surface shader** (`SurfaceRenderer.cpp:150-502`, strings plus 8 files) is the hardest one to port
  and to compare. It gets its own screenshot check.
- **Lighting:** `gl_LightSource`, `gl_FrontMaterial` and `gl_LightModel` in the water and surface shaders become
  explicit uniforms that copy Vrui's viewer headlight. The exhibit runs without shading today, so this matters for
  `-uhs` and `-rws` only.

### 7.3 C++ GL code

- **Render targets:** RGB32F is not a required renderable format in GL 4.6 core (spec Table 8.12), and the water
  quantity and derivative targets use it. They move to RGBA32F; the extra memory traffic is measured in G1.
- **Formats:** `GL_LUMINANCE*` becomes `GL_RED`/`R32F`, including the CFL readback; `GL_CLAMP` becomes
  `GL_CLAMP_TO_EDGE`.
- **Drawing:** the 29 `glBegin` blocks become a full-screen quad and a grid mesh in vertex buffers; the
  `GL_QUAD_STRIP` index buffers of the depth and water meshes become triangle strips; the matrix stack becomes glm
  matrices; EXT framebuffer calls become core ones.
- **State:** the 41 `glPushAttrib`/`glPopAttrib` pairs have no core equivalent; every pass sets the state it needs
  explicitly (blend, viewport, draw buffers, depth test).

### 7.4 Phase 1 spike

Before the bulk port, one small program on Intel, AMD and NVIDIA Windows drivers (and Mesa on Linux): an RGBA32F
target with two draw buffers, rectangle-texture sampling, one quad-strip mesh as a triangle strip, a `GL_RED` float
readback and a timer query. If a driver fails, a 4.6 compatibility context can carry the old shaders while that
driver issue is worked around; it is not the target (old Intel GPUs get only critical fixes, and GL on D3D12 for
Windows on ARM stops at 3.3, 02 §2.2).

## 8. "Simple on Windows"

- **Download:** a portable zip with `sandbox.exe`, its DLLs, shaders, colour maps and default worlds. Unzip and run.
  An installer (Inno Setup or WiX) only if users ask; read their licences first (02 §4.4). Check what the Orbbec
  EULA allows the zip to ship.
- **First-run wizard:** pick the projector display, pick the camera (it lists what is plugged in), box layout,
  projector calibration, save `rig.toml`. Without a camera it starts on a synthetic scene, so the user sees it work
  at once.
- **Camera drivers:** a one-page guide per camera; for the Kinects, Zadig with screenshots and the USB controller
  warning. Driver installers are not bundled (signing rules, 02 §4.4).
- **Exhibit PC:** start at login, sleep off, Windows Update restarts outside opening hours, screen saver inhibited by
  the app. A short guide plus a "kiosk" checklist in the panel.
- **Signing:** apply to SignPath Foundation, which signs open-source projects free (02 §4.4). Until then the zip is
  unsigned and SmartScreen warns once.
- **CI:** GitHub Actions builds Windows and Linux on every push and runs the unit tests on both. Screenshot tests run
  on Linux CI only, with Mesa's software renderer, and check output, not speed (02 §4.3).
- **Tests to add** (none exist for these today, 01 §9.7): command parser (every one of the 77 commands is sent once),
  config loading, stream file reader, calibration import and the eigen-solve against a known matrix, codecs if remote
  stays, and screenshot comparison of the synthetic scene.

## 9. Keeping the same performance

The heavy water and effect work is GPU fragment passes; ported one for one they do the same arithmetic on the same
textures. But some real work is on the CPU (Physarum moves 80,000 agents every frame and uploads a float texture,
`Sandbox.cpp:935`; the depth filter and hand extraction run on their own threads), and MSVC and GCC can differ there.
None of it is measured today: the `BENCH` timer wraps only the CPU-side submit of the water loop (01 §7). So:

- **G0, baseline, on the current build (before new code).** A patch on its own branch, budgeted at about a week
  because it changes behaviour, not just adds timers:
  - GPU timer queries (`ARB_timer_query`) around the water loop, each overlay and the surface pass; CPU time per
    `frame()` stage and per filter and hand-thread frame.
  - A deterministic benchmark mode: fixed simulation time step and seeded randomness, because today
    `totalTimeStep = getFrameTime() * waterSpeed` (`Sandbox.cpp:4839`) makes a faster build run fewer sub-steps.
  - Log `GL_RENDERER`, `GL_VERSION` and the compositor (the KB says Mesa iGPU, the Vrui cfg says NVIDIA HDMI).
  - Protocol: synthetic stream, `-fpv` with the rig's matrix, the same window size and water grid, the fixed command
    script (`addWater 0.8`, three `waveBurst 1.0`), 3 runs of 3,000 frames after a 150-frame skip. Record median and
    p95 of GPU ms per water sub-step, GPU ms per pass, CPU ms per stage, and frame time. Repeat with the abyss scene
    and with all effects on. Save screenshots at fixed frames.
- **G1, Linux parity:** the new build on the same machine and GPU, same protocol: medians and p95s within 10% of G0.
  Pixel comparison within a small tolerance for terrain, colour map, contours and water at fixed frames. The chaotic
  effects (reaction-diffusion, Physarum, the abyss game) are judged by statistics (coverage, agent counts, frame
  cost) and a side-by-side visual check, not per pixel.
- **G2, Windows:** the same protocol on a Windows PC, within 10% of G1 on the same hardware, so the reference PC
  dual-boots (§12). Repeat the latency test on Windows, because a borderless window goes through the desktop
  compositor and may add a frame (not verified).
- **G3, rig:** the live camera at full rate for a one-hour soak; camera frames processed divided by frames delivered
  at least 99% (the triple buffer drops frames by design, so "no drops" cannot be the rule); sand-to-projection lag
  no worse than the current build, filmed with a phone at high frame rate. The current build's rig numbers are
  taken in Phase 0.

The new build does not replace the exhibit build until G1 and G3 pass.

## 10. Phases, effort and risks

The exhibit keeps running on the current build throughout. Each phase ends with a program that runs.

| Phase | Outcome | Gate | Estimate |
|---|---|---|---|
| 0. Baseline | Camera model confirmed; exhibit switched to `-fpv`; G0 patch and numbers on the synthetic stream and on the rig; stream format written down; decisions in §12 taken | G0 recorded | 2-3 weeks |
| 1. Skeleton and spike | CMake + vcpkg; SDL3 window on a chosen display; GL 4.6 core; ImGui panel; config; TCP control; synthetic and file depth sources; CI on Windows and Linux; the §7.4 spike on three vendors | Synthetic terrain on both OSes | 2-3 weeks |
| 2. Core sandbox | Depth filter, elevation, colour map, contours, water; all core shaders and the generated surface shader ported; lighting, formats, quad strips and state clean-up; calibration file import | G1, plain sandbox | 5-6 weeks |
| 3. Cameras and calibration | Kinect v1 and Orbbec backends; box-layout step, disk finder, projector calibration; hands and rain; grids if kept | G3 on the rig with today's camera | 5-7 weeks |
| 4. Fork features, straight port | Effects in today's order with named uniforms, worlds as command files, playlists, abyss game, toys, sculpt, shockwaves, halos, eggs, arcade and script-cycle actions, auto-cycle | G1 with all effects | 6-8 weeks |
| 5. Windows release | Portable zip, first-run wizard, camera guides, kiosk guide, signing | G2 | 2-3 weeks |
| 6. Switch over | The rig runs the new build; the old build stays installed as a fallback for a month | soak test | 1 week |

**Total: about 24 to 32 weeks, 6 to 8 months, for one developer working with coding agents.** These are estimates,
not measurements. Coding agents speed up the volume (about 14,000 lines of upstream C++ mostly kept, `Sandbox.cpp`
rewritten, about 4,500 shader lines, 2,500 lines of scripts replaced). They do not speed up rig time, parity
debugging and testing on three GPU vendors, which is why phases 0, 3 and 5 are as long as they are. The review
reached the same range (03, "Effort estimate").

Not in the total, each a separate decision: the Kinect v2 backend (about 1-2 weeks), the effect-stack generalization
after parity (§5.2, about 2-3 weeks), remote streaming (4,900 lines), RealSense.

| Risk | Mitigation |
|---|---|
| The camera on the rig is not what the docs say | Phase 0 reads the USB IDs before any camera work |
| Calibration accuracy changes with a different depth path | Kinect v1 backend reuses Kreylos's intrinsics file and correction maths; G3 compares projected contours on the sand |
| GL core port changes results (RGB32F targets, luminance, `GL_CLAMP`, quad strips, lost state from push/pop, `smoothstep(e,e,x)` and `pow` NaN cases, KB §7) | §7.4 spike first; shaders ported one at a time with the old one kept for A/B; screenshot comparison in G1 |
| OpenGL driver differences on Windows; old Intel in legacy driver mode; Windows on ARM only GL 3.3 | Spike on Intel, AMD, NVIDIA; Windows on ARM declared unsupported |
| Femto Bolt depth needs a closed GPU library | Check before recommending it (§4); otherwise recommend a Gemini 330 or stay with Kinect |
| Kinect drivers on Windows: Zadig step; libfreenect2 unmaintained and picky about USB controllers | Guides with screenshots; Orbbec as the recommended new camera |
| Behaviour lost in the move: 143 cfg keys, 77 commands, 33 flags, key bindings, script cycles, launcher duties | 01 §2 is the checklist; each phase ticks off its part; a test sends every command |
| Kreylos's later work (5.2 clipping, calibration tools) no longer merges | Accepted; port single features by hand when wanted |
| "More options" bloats the code | All options come from the one declaration (§5.3); no per-option UI or parsing code |
| Licence: Apache-2.0 libraries do not combine with GPLv2-only code | The code is GPL-2-or-later (80 of 84 files say so; the other 4 are fork files); release under GPLv3 (§11) |

## 11. Licence

The rewrite ports Kreylos's algorithms, shaders and Kinect depth-correction maths, so it stays a derivative of
SARndbox and his Kinect package and stays GPL. libfreenect, libfreenect2 and librealsense are Apache-2.0 (the first
two dual-licensed with GPL-2), which is compatible with GPLv3 but not GPLv2 (02 §6.3), so the released program is
distributed under GPLv3, which the "or any later version" clause allows. The four fork files without a licence
header (`AbyssSpriteDefs.*`, `EggTriggers.*`) get one. Orbbec's MIT SDK is compatible; its EULA'd extension library
needs a read before the zip ships it. Credit to Kreylos and upstream stays as in `README.md`. Not legal advice. Not
using the Microsoft Kinect SDKs avoids their EULA question.

## 12. Decisions for Robert

1. Is the rig camera a Kinect v1, as the 2026-07-09 calibration says? (Phase 0 checks it in any case.) Which camera
   should a new Windows install use: Femto Bolt (after the depth-engine check), or a used Kinect?
2. Switch the exhibit to the calibrated projector matrix (`-fpv`) now? The rewrite assumes yes.
3. Linux stays a full target from the same code? Recommended: yes, the rig runs Linux.
4. Tuning panel as an overlay on the projector, or a second window on an operator monitor? One first.
5. Which Windows PC is the reference for G2? It needs to dual-boot Linux for the same-hardware comparison.
6. Keep or drop: remote streaming (`-remote`, `SARndboxClient`), the roughness/absorption grids (`t`/`y` keys, menu
   Load/Save), Kinect v2 support, RealSense.
7. Is giving up upstream merges acceptable?

## Review findings and where they went

| 03 finding | Taken up in |
|---|---|
| 1. Rig camera is a Kinect v1 | Answer 3, §4, §10 phase 0 and 3, §12.1 |
| 2. Box-layout tool and disk finder not in the repo | §1, §3 `calib/`, §10 phase 3 |
| 3. GL core port bigger | §1, §7.2-7.4, §10 phase 2 |
| 4. Exhibit runs without the projector matrix | §7.1, §9 G0, §12.2 |
| 5. Performance gate not measurable as written | Answer 5, §6 CFL row, §9 |
| 6. Missing subsystems and duties | §3 `app/`, `input/`, `camera/`, `grids/`; §5.4; §8 exhibit PC; §12.6 |
| 7. Redesign and port at once | §5.2, §10 phase 4 |
| 8. Worlds as command lists | §5.1, §5.3 |
| 9. Camera scope, Femto Bolt check, units | §4 |
| 10. TCP reachable from a web page | §3 `control/`, §5.5 |
| 11. Numbers and stale statements | §1, §3, §10 |
| 12. Things to drop or defer | §3 (`--send`), §5.4, §6 deferred list, §8 CI, §10 "not in the total" |
