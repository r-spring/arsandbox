# Rewriting the AR Sandbox so it runs simply on Windows

Plan for a full rewrite of this fork (Kreylos's SARndbox 5.1 plus the fork's additions), written 2026-12-09.
The goal: someone can install and run it on Windows without building Linux toolkits, it runs as fast as today,
and it has more ways to customize and tune it. Linux keeps working from the same code.

Evidence it rests on (all in this folder):
- `01-inventory.md`: what the current code depends on and what must survive, with file:line references (card 6616fb).
- `02-windows-landscape.md`: cameras, graphics, UI, packaging and licences on Windows in December 2026, with
  sources (card 1c561b).
- `03-review.md`: an independent review of this plan.
- Card 91548b (Robert's own) on Rust: a Rust port is a rewrite with little gain, because the heavy work runs on the
  GPU.

## The answer in short

1. **Keep C++ and keep the algorithms; replace only what ties the app to Linux.** That is Vrui (app loop, windows,
   input, tool plug-ins, menus, config files, threads) and Kreylos's Kinect package (camera drivers, calibration,
   stream files), plus the app's own FIFO control pipe and shell scripts. Kreylos supports neither Windows nor
   virtual machines. The water simulation, depth filter, terrain shading and every fork effect are ported, not
   redesigned.
2. **New base:** one C++20 program built with CMake + vcpkg, using SDL3 (windows, displays, keyboard, arcade
   buttons), OpenGL 4.6 core profile (the same GPU passes; shaders updated to GLSL 4.50) and Dear ImGui (tuning
   panel). The same source builds with MSVC on Windows and GCC/Clang on Linux.
3. **Cameras behind one small interface,** with a backend per SDK: recorded and synthetic streams (always), Orbbec
   SDK v2 (Femto Bolt, Gemini 330: the depth cameras still sold new), Kinect v2 through libfreenect2 (today's rig)
   and Intel RealSense.
4. **Customization becomes data, not code:** a settings file per rig, a file per world, an effect stack per world,
   every tunable value declared once (that declaration gives it a slider, a config key and a control command), and
   a live tuning panel that can save a world.
5. **Same performance is a gate, not a hope.** No GPU timing exists today: the only number on record (3.2 ms) is
   CPU submit time. So step one adds GPU timers to the current build and records a baseline; the rewrite must match
   it within 10% on the same machine before it replaces anything, then on Windows.
6. **Effort:** roughly 5 to 7 months for one developer working with coding agents (estimate, §10). The exhibit keeps
   running on the current build until the new one passes every gate on the rig.

Not chosen: porting Vrui to Windows, WSL2, a game engine (Unity, Godot), Rust with wgpu, Vulkan or Direct3D (§2).

## 1. What stops Windows today

From `01-inventory.md` unless marked:

- **Almost everything touches a Linux-only library.** Of 28,120 C++ lines, 20,659 include a Vrui, Kinect or other
  Kreylos-library header; 7,461 are plain C++ (the abyss game, nav field, Physarum simulation, fist-bump, hand
  tracker, shockwaves, eggs, blob finder) (01 §0, §8.2).
- **Vrui owns the program:** `main()`, the frame loop, the X11/GLX window, keyboard and mouse, the tool plug-ins
  (water tools, sculpting), the 12 key-bound event tools, the GLMotif menu and water dialog, the config format,
  threads and sockets (01 §1.3-1.8).
- **The Kinect package** opens the camera, supplies intrinsics and depth correction, reads and writes stream files,
  and finds the calibration disk for `CalibrateProjector` (01 §1.8, §3.6, §3.7).
- **The app's own Linux code:** the control pipe is a POSIX FIFO read inside `Sandbox::frame()` (77 commands in one
  2,380-line function); world changes run shell scripts through `system("... &")`; `strcasecmp` and
  `__PRETTY_FUNCTION__` need MSVC equivalents (01 §1.9, §6).
- **The glue is Linux shell and Python:** 18 world scripts, next/previous/toy/cycle scripts keeping state in `/tmp`,
  a launcher that uses `lsof`, `xrandr` and `zenity`, and a 1,085-line arcade daemon reading `/dev/input/js0`
  (01 §2.5, §2.6).
- **The GPU code is legacy OpenGL:** no `#version` in any of the 35 core shaders or 13 toys, texture rectangles,
  `gl_FragColor`, the fixed-function matrix stack (71 calls), immediate-mode drawing (29 `glBegin`) and EXT
  framebuffer objects (72 calls). It runs on Mesa today; whether every Windows driver accepts all of it is not
  confirmed (02 §2.2) (01 §1.7, §4).

## 2. Options considered

| Option | Verdict | Why |
|---|---|---|
| Port Vrui and the Kinect package to Windows | No | Vrui is a full VR toolkit and the app uses a small part of it; Kreylos does not support Windows (02 §6.1), so every upstream release would need re-porting. More work than replacing the part used. |
| Run today's build in WSL2 | No | Kreylos: it does not run in a VM (02 §6.1); Kinect v2 needs USB 3 isochronous transfer through USB passthrough; GPU goes through a translation layer. Not "simple". |
| Unity / Godot / openFrameworks | No | The existing Windows sandboxes chose these, all on Kinect v1/v2 and all stale since 2017-2019 (02 §6.2). Water and effects are custom GPU passes either way, cameras still need native SDK code, Unity's licence does not fit a GPL codebase, and an engine is a large runtime for a full-screen terrain renderer. |
| Rust + wgpu | No | Card 91548b: little gain. Camera SDKs are C/C++, and naga reads GLSL only from 4.40 (02 §2.3), so all shaders would be rewritten in WGSL anyway. |
| Vulkan or Direct3D 11/12 | Not now | No measured need, much more code (pipelines, descriptors, HLSL), and D3D is Windows-only. Shaders in GLSL 4.50 keep a later SPIR-V route open. |
| **C++20, SDL3, OpenGL 4.6 core, Dear ImGui, CMake + vcpkg** | **Yes** | Removes every Linux-only dependency with the least new code, keeps the shader maths, keeps Linux, and every library is in vcpkg except the libfreenect2 and Orbbec SDKs (02 §4.1). |

## 3. Target architecture

One executable, `sandbox`, and a small command-line client, `sandboxctl`. One folder per module:

| New module | Replaces (01 reference) | Content |
|---|---|---|
| `app/` | Vrui Application and frame loop, `Sandbox.cpp` (5,740 lines with header) | SDL3 main loop in the same order as today's `frame()` then `display()` (01 §5.2-5.3): input, newest depth frame, logic, simulation steps, render, present. Projector window borderless full screen on a chosen display; optional operator window. |
| `config/` | Vrui `ConfigurationFile`, `etc/SARndbox.cfg` (143 keys), 33 command-line flags | TOML (toml++) with defaults and validation; the parameter registry (§5.3). Defaults are taken from the **shipped cfg**, not the code, where they differ (01 §0.5). |
| `control/` | FIFO and the 75-branch dispatcher in `frame()`, `bin/sarnd` | Line protocol on `127.0.0.1` TCP; the 77 command names stay; a command table instead of an if-chain; replies (`ok`, errors, `get` values). `sandboxctl` sends one line. |
| `input/` | Vrui event tools and tool classes, `etc/vrui-app-SARndbox.cfg`, `bin/arcade-buttons.py` | Keyboard, mouse and joystick through SDL3, mapped to named actions in `input.toml`. Spring-loaded water buttons and whale steering move from the daemon into the app. |
| `camera/` | Kinect `DirectFrameSource`, `FileFrameSource`, `MultiplexedFrameSource` | `DepthSource` interface (open, start, newest frame, intrinsics); backends per §4; `tools/synth-kinect.cpp` scenes built in. |
| `calib/` | `CalibrateProjector` (948 lines), BoxLayout and ProjectorMatrix readers | Calibration wizard inside the app, using the same tie-point method and solve (Eigen instead of `Math::Matrix::jacobiIteration`); imports today's `BoxLayout.txt` and `ProjectorMatrix.dat` unchanged (01 §3.1-3.2). |
| `core/` | FrameFilter, HandExtractor, FindBlobs, DepthImageRenderer, ElevationColorMap, SurfaceRenderer, WaterTable2, WaterRenderer, the three tools (about 8,000 lines) | Kreylos's algorithms, with Vrui types swapped for glm/Eigen and `std::thread`/`std::atomic`. |
| `gpu/` | `Shader`, `TextureTracker`, `GLObject`/`GLContextData`, GL wrappers | Shader program with named uniforms, texture/framebuffer helpers, a full-screen-quad and mesh helper replacing immediate mode, GPU timer queries. One GL context, so no per-context data machinery. |
| `effects/` | CrustField, ReactionField, PhysarumField/Sim, ShadertoyAdapter, Shockwave, HandTracker, FistBumpDetector (about 4,100 lines) | One module per effect (§5.2). |
| `games/` | AbyssGame, NavField, AbyssSpriteAtlas/Defs, EggTriggers (about 4,450 lines) | Logic ported as is; sprite UVs read from the existing `atlas.json` instead of compiled-in tables (01 §3.5). |
| `ui/` | GLMotif main menu and water dialog, GLFont world label | Dear ImGui panel (§5.4); the world label drawn with an ImGui or stb_truetype font. |
| `remote/` (optional) | RemoteServer/Client, SARndboxClient, compressors (4,900 lines, upstream) | Only if still used (§12). The wire format and codecs are plain C++ and portable (01 §3.8). |

Threads stay as today (01 §5.1): camera SDK thread → filter thread → latest-frame triple buffer → main thread; a
hand-extraction thread beside the filter. A triple buffer is about 50 lines with `std::atomic`. All GL work stays
on the main thread, and the per-frame order stays deterministic because commands, readbacks and tools assume it
(01 §5.4).

## 4. Cameras

| Backend | Why | Windows steps for the user | Licence |
|---|---|---|---|
| File playback + synthetic | Runs with no hardware; tests, CI, demos | none | ours |
| Orbbec SDK v2: Femto Bolt / Mega, Gemini 330, Astra 2 | Current ToF and stereo cameras, sold new; Femto Bolt is Orbbec's Azure Kinect replacement; SDK v2.10.6 (2026-09) | Orbbec installer, one metadata script as admin | MIT |
| Kinect v2 via libfreenect2 | Today's rig and most existing sandboxes | Zadig: switch the driver to libusbK once; needs an Intel or NEC USB 3 controller | Apache-2.0 / GPL-2 (text unread, 02 §1.2) |
| Intel RealSense via librealsense | Common, in vcpkg, active (2.59.2, 2026-11); owner changing to Cognex | SDK installer | Apache-2.0 |

- **Recommended camera for new Windows installs: Orbbec Femto Bolt.** No driver swap, in production, factory
  intrinsics. Kinect v2 stays supported for existing rigs, with the Zadig step documented.
- **Skipped for now:** Microsoft Kinect SDK 2.0 (proprietary, lists Windows 8 only, EULA may conflict with the GPL,
  02 §6.3), Kinect v1 and Azure Kinect (end of life). Each can be added later as one more backend.
- **Stream files:** the playback backend reads today's `.depth` streams (format in 01 §3.7, partly defined inside the
  Kinect library; the writer in `tools/synth-kinect.cpp` shows most of it) so recorded sessions and synthetic scenes
  keep working. If the full format cannot be recovered, recordings are re-made in a new simple format.
- **Intrinsics:** each backend reads factory intrinsics from its SDK (libfreenect2 `getIrCameraParams`, Orbbec and
  RealSense calibration calls) and builds the depth-to-3D projection. Open point: where today's build gets the rig's
  Kinect v2 intrinsics is not established (no file exists for its serial, 01 §3.6, §9.1). Phase 0 compares the
  current build's values with libfreenect2's before anything depends on them.
- **Build:** libfreenect2 is not in vcpkg and has had no commit since 2020, so the repo carries an overlay port pinned
  to v0.2.1. The Orbbec SDK is found with `find_package(OrbbecSDK)`. Each backend is a CMake option, so a build
  without a vendor SDK still compiles.

## 5. Customization

### 5.1 Settings as data

- `rig.toml`: camera backend and serial, projector display, calibration files, box size, scale. One per sandbox.
- `worlds/<name>.toml`: colour map, contours, water look, effect stack with parameters, label. Replaces the 18 world
  scripts and `worlds.catalog`; `playlists/<name>.toml` replaces `worlds.list` and the playlists; auto-cycle reads a
  playlist instead of running a script through `system()`.
- `input.toml`: keys, mouse buttons and arcade buttons to actions. Replaces the per-user Vrui config, which today
  lives outside the repo, holds absolute paths and rebinds keys silently when the registration order changes
  (01 §2.4).
- Existing `.cpt` colour maps are read unchanged (01 §3.3).
- Every file is optional: built-in defaults run a plain sandbox with no config at all.

### 5.2 Effects as modules

`SurfaceRenderer` already builds one shader from per-feature GLSL snippets, but every new effect also edits the
renderer and `Sandbox.cpp`, and uniforms are matched by registration order, so a mismatch fails silently (KB §7).
In the rewrite:

- An effect declares in one place: its GLSL snippet, its textures, its parameters, and, if it simulates something
  (reaction-diffusion, Physarum, crust, abyss creatures), its update step and the inputs it reads (elevation, water
  depth and flow, hands).
- The renderer builds the surface shader from the active world's effect stack and sets uniforms **by name**, so
  adding an effect touches no other file.
- The Shadertoy adapter becomes the generic "user shader" effect: drop a `.glsl` file into `effects/user/` and it
  appears in the panel.

### 5.3 One parameter declaration, four uses

Each tunable value is declared once: name, type, range, default, unit, and whether it scales with the sandbox
(today's `sf = scale/100` rule, KB §7). From that one declaration it gets:

1. a key in the TOML files,
2. a slider or toggle in the tuning panel,
3. a control command (`set water.maxSteps 10`, `get water.maxSteps`), next to the 77 existing command names,
4. validation: values are clamped to the range, with a warning in the log.

This gives "more options" without writing UI or parsing code per option, and removes the code-versus-cfg default
drift found in 01 §0.5.

### 5.4 Tuning panel

- Dear ImGui on a second monitor (operator window), or as an overlay on the projector toggled by a key.
- Pages: Camera (live depth view, filter settings), Calibration (wizard), World (colour map, effects, parameters,
  save as world), Water (today's water dialog), Performance (§6), Controls (input mapping).
- Shader hot reload watches the shader folder rather than single files, so it fires on editor saves that write a
  new file and rename it (today it misses those, and it does not watch the Physarum shader at all, 01 §2.7).

### 5.5 Control and scripting

- The 77 command words stay, now on `127.0.0.1:<port>` TCP, bound to loopback only. Any language can send a line;
  `sandboxctl world next` replaces the shell scripts.
- Gone: the FIFO keep-alive, the 1,023-bytes-per-frame read and the 0.12 s sleeps in scripts (01 §2.1).
- The arcade daemon goes away: SDL3 reads the encoder as a joystick and `input.toml` maps raw button numbers
  (not SDL gamepad mappings, because DragonRise encoders share IDs with other devices, 02 §5). The real button
  numbers still need capturing on the hardware (01 §2.6).

## 6. Optimization options

All on the Performance page and in `rig.toml`, with three presets (Low, Default, High):

| Option | Today | Effect |
|---|---|---|
| Water grid resolution | `-wts`, default 640×480 | The biggest GPU cost lever. |
| Water max steps, CFL amortization | `waterMaxSteps`, `waterAmortizeCfl` | Kept as they are. |
| CFL readback | blocking 1×1 `glReadPixels` on the first sub-step (01 §4.4) | Asynchronous readback through a pixel buffer and fence, one frame late: no stall. |
| Grid readbacks for game logic | blocking `glGetTexImage` of water, snow, crust, reaction (01 §4.4) | Same asynchronous path; logic already tolerates one frame of lag (01 §4.4). |
| Depth averaging, hole filling | `-nas` 30 slots | Latency against noise. |
| Render scale | none | Effects at lower resolution on weak GPUs. |
| Effect stack per world | build-time and cfg flags | Turn costly effects off per world. |
| Vsync, simulation rate | set by Vrui | Simulation rate independent of the display rate. |
| GPU choice on laptops | not possible (KB §4h: the RTX sits idle) | `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` exports in the exe (02 §2.4). |
| Per-pass GPU timing | none (01 §4.5, §7) | GL timer queries per pass, shown live; `--bench` prints today's `BENCH` line plus GPU milliseconds. |

Later, only if a measurement asks for it: a compute-shader water path (GL 4.3+), half-float textures where
precision allows, SIMD or threads in the depth filter.

## 7. Graphics port

- **Target:** OpenGL 4.6 core profile, GLSL 4.50 shaders.
- **Shaders (35 core + 13 toys, about 4,500 lines):** add `#version 450`; `varying`/`attribute` become `in`/`out`;
  `texture2DRect` becomes `texture`; `gl_FragColor`/`gl_FragData` become declared outputs; matrices come in as
  uniforms. Rectangle textures (`sampler2DRect`) are part of core OpenGL since 3.1 (from memory; 02 §2.2 found a
  conflicting snippet, so the phase 1 spike checks it on Intel, AMD and NVIDIA), so pixel addressing and every
  coordinate stay as they are.
- **C++ GL code:** the 29 `glBegin` blocks become a full-screen quad and a grid mesh in vertex buffers; the matrix stack
  becomes glm matrices; EXT framebuffer calls become core framebuffer calls; float formats (R32F, RGB32F, RGBA32F)
  are all core.
- **Fallback:** if a driver problem appears, a 4.6 compatibility context runs the current shaders nearly unchanged
  while the port finishes. Not the target, because old Intel GPUs get only critical driver fixes (02 §2.2) and
  GL-over-D3D12 (Windows on ARM) stops at 3.3.

## 8. "Simple on Windows"

- **Download:** a portable zip with `sandbox.exe`, its DLLs, shaders, colour maps and default worlds. Unzip and run.
  An installer (Inno Setup or WiX) only if users ask; read their licences first (02 §4.4).
- **First-run wizard:** pick the projector display, pick the camera (it lists what is plugged in), calibrate, save
  `rig.toml`. Without a camera it starts on a synthetic scene, so the user sees it work at once.
- **Camera drivers:** a one-page guide per camera; for Kinect v2, Zadig with screenshots and the USB controller
  warning. Driver installers are not bundled (signing rules, 02 §4.4).
- **Signing:** apply to SignPath Foundation, which signs open-source projects free (02 §4.4). Until then the zip is
  unsigned and SmartScreen warns once.
- **CI:** GitHub Actions builds Windows and Linux on every push and runs the unit tests. Runners have no GPU, so a
  synthetic run with a software renderer checks output, not speed (02 §4.3).
- **Tests to add** (none exist today for these, 01 §9.7): command parser, config loading, stream file reader,
  calibration import, codecs if remote stays, and screenshot comparison of the synthetic scene.

## 9. Keeping the same performance

The heavy work is GPU fragment passes; ported one for one they do the same arithmetic on the same textures, so the
cost should not change. That is checked, not assumed. Today there is no GPU number at all: the `BENCH` timer wraps
the CPU-side submit of the water loop (01 §7).

- **G0, baseline (before new code):** a small instrumentation patch to the current build on its own branch: GL
  timer queries around the water loop, the overlays and the surface pass, and frame time with vsync off. Run the
  existing recipe (KB §4j): synthetic stream, a fixed command script (`addWater 0.8`, three `waveBurst 1.0`), skip
  150 frames, record median and p95 of GPU ms and frame ms, and water sub-steps per frame. Repeat with the abyss
  scene and with all effects on. Save screenshots at fixed frames.
- **G1, Linux parity:** the new build on the same machine and GPU: median and p95 GPU and frame time within 10% of
  G0, water sub-steps per frame within 5%, screenshots of terrain and contours within a small per-pixel tolerance
  (needs a fixed time step and seeded randomness in both builds for that run).
- **G2, Windows:** the same runs on a Windows PC; on the same hardware, within 10% of G1. Reference PC to choose
  (§12).
- **G3, rig:** the live camera at full rate, no dropped frames over a one-hour soak, and sand-to-projection lag no
  worse than the current build (filmed with a phone at high frame rate). Note: the current build has not yet been
  validated on the physical projector, and its launcher runs without the projector matrix (01 §2.2, §6). G3 first
  needs one rig run of the current build to compare against.

The new build does not replace the exhibit build until G1 and G3 pass.

## 10. Phases, effort and risks

The exhibit keeps running on the current build throughout. Each phase ends with a program that runs.

| Phase | Outcome | Gate | Estimate |
|---|---|---|---|
| 0. Baseline | G0 numbers and screenshots; one rig run of the current build; Kinect v2 intrinsics source found; stream format written down | G0 recorded | 1-2 weeks |
| 1. Skeleton and spike | CMake + vcpkg; SDL3 window on a chosen display; GL 4.6 core; ImGui panel; TOML settings; TCP control; synthetic and file depth sources; CI on Windows and Linux; one water shader ported and run on Intel, AMD and NVIDIA | Synthetic terrain on both OSes | 2-3 weeks |
| 2. Core sandbox | Depth filter, elevation, colour map, contours, hill shading, water; all core shaders ported; `BoxLayout.txt` and `ProjectorMatrix.dat` import | G1, plain sandbox | 4-5 weeks |
| 3. Cameras and calibration | Orbbec, libfreenect2, RealSense backends; calibration wizard; hands and rain | G3 on the rig (Linux, Kinect v2) | 3-4 weeks |
| 4. Fork features | Effects as modules, worlds and playlists, abyss game, toys and user shaders, sculpt, shockwaves, halos, eggs, arcade mapping, auto-cycle | G1 with all effects | 6-8 weeks |
| 5. Windows release | Portable zip, first-run wizard, camera guides, signing | G2 | 2 weeks |
| 6. Switch over | The rig runs the new build; the old build stays installed as a fallback for a month | soak test | 1 week |

Total roughly 19 to 25 weeks: 5 to 7 months for one developer working with coding agents. These are estimates,
not measurements. Volume: about 24,000 lines of the exhibit app move (01 §1.1), of which about 7,500 are plain
C++ that port almost unchanged; `Sandbox.cpp` and the Vrui-facing parts are rewritten. The slow parts are
calibration, visual parity and rig time, which need the hardware. Remote streaming (4,900 lines) is not in the
estimate.

| Risk | Mitigation |
|---|---|
| Kinect v2 on Windows: libfreenect2 unmaintained, driver swap, fails on some USB controllers (02 §1.2) | Recommend Femto Bolt for new installs; Kinect v2 supported, documented as fiddly |
| Rig calibration changes with a different intrinsics source | Phase 0 finds today's source and compares; G3 compares projected contours on the sand |
| Shader port changes results subtly (`smoothstep(e,e,x)` and `pow` NaN cases, unclamped float targets, KB §7) | Screenshot comparison in G1; shaders ported one at a time with the old one kept for A/B |
| OpenGL on Windows: rectangle textures and float targets unverified on all three vendors; old Intel in legacy driver mode; Windows on ARM only GL 3.3 | Phase 1 spike on Intel, AMD, NVIDIA; Windows on ARM declared unsupported |
| Kreylos's later work (5.2 clipping, calibration tools) no longer merges | Accepted; port single features by hand when wanted |
| "More options" bloats the code | All options come from the one declaration (§5.3); no per-option UI or parsing code |
| Licence: Apache-2.0 libraries do not combine with GPLv2-only code | The code is GPL-2-or-later (80 of 84 files say so; the other 4 are fork files); release under GPLv3 (§11) |
| Behaviour lost in the move: 143 cfg keys, 77 commands, 33 flags, key bindings | 01 §2 is the checklist; each phase ticks off its part; a test sends every command |

## 11. Licence

The rewrite ports Kreylos's algorithms and shaders, so it stays a derivative of SARndbox and stays GPL. librealsense
(and possibly libfreenect2) are Apache-2.0, which is compatible with GPLv3 but not GPLv2 (02 §6.3), so the released
program is distributed under GPLv3, which the "or any later version" clause allows. The four fork files without a
licence header (`AbyssSpriteDefs.*`, `EggTriggers.*`) get one. Credit to Kreylos and upstream stays as in
`README.md`. Not legal advice. Not using the Microsoft Kinect SDK avoids its EULA question.

## 12. Decisions for Robert

1. Which camera must work on Windows on day one: Kinect v2 (today's rig), Femto Bolt, or both?
2. Linux stays a full target from the same code? Recommended: yes, the rig runs Linux.
3. Tuning panel on a second monitor, or an overlay on the projector?
4. Is giving up upstream merges acceptable?
5. Which Windows PC is the reference for G2?
6. Is remote streaming (`-remote` and `SARndboxClient`) still used? If not, it is dropped, which saves 4,900 lines.
