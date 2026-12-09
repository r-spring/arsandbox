# 01 — Dependency and surface inventory (AR Sandbox fork, for a Windows-portable rewrite)

Card 6616fb, worker of orchestrator b181df. Evidence base only: this file does not design the rewrite.
Snapshot: branch `task/6616fb`, HEAD `d5f41cc` (2026-12-09). Every claim cites `file:line` or the command that shows it.
Commands are run from the repo root. Nothing was built or run; the only things read outside the repo are the
installed Vrui/Kinect headers and one installed Kinect calibration file (section 3), named where used.

**How to read counts.** Qualified-name counts (`grep -oE "\bNS::[A-Za-z_0-9]+" | wc -l`) are a lower bound: Vrui, Geometry
and GL types are often reached through typedefs (`Point`, `Scalar`, `PTransform`) and unqualified GL calls. Include counts
(`grep -hoE '^#include <NS/' | wc -l`) are exact. "Root" means the 84 `*.cpp *.h *.icpp` files in the repo root; the
makefile builds three executables from them (`makefile:99-101,171-239`).

## 0. Findings that change how the rewrite should be scoped

1. **One class owns the app: `Sandbox.cpp`, 5,252 lines** (3,728 added by the fork, `git diff --numstat aa83088 HEAD`). `Sandbox::frame()` is
   `Sandbox.cpp:2421-4801` (2,380 lines) and contains the whole control-pipe dispatcher (75 `isToken` branches, lines 3554-4748).
2. **Only about a quarter of the C++ is free of any Vrui/GL/Kinect include.** Files with no `<GL|Vrui|GLMotif|Misc|Geometry|Math|IO|Threads|Comm|Kinect|Images|Video|Realtime>/` include:
   7,461 of 28,120 lines (command at 6.1). This is a direct-include test; compressors pull `IO/File.h` through their headers.
   The portable "pure logic" set is `AbyssGame`, `NavField`, `PhysarumSim`, `EggTriggers`, `FistBumpDetector`, `HandTracker`, `Shockwave`, `FindBlobs`, `AbyssSpriteDefs`.
3. **The control pipe is not Vrui's CommandDispatcher.** It is a hand-written POSIX FIFO read in `frame()` (`Sandbox.cpp:1773`, `:3523`); nothing in the repo calls `CommandDispatcher`
   (`grep -n CommandDispatcher *.cpp *.h` returns nothing). The KB's remark that Vrui's stdin dispatcher accepts `saveScreenshot` is Vrui-internal behaviour and is not exercised by repo code.
4. **The KB is partly stale against the code** (see 2.1, 2.5): the pipe has a cross-frame line accumulator (`controlPipeCarry`, `Sandbox.cpp:3527-3541`), `Shader::setNumUniforms` is now sized
   from the linked program (`Shader.cpp:100-104`), the code ships 13 toys not 11, and `arcade-map.json` has buttons 2-11 not 0-10.
5. **Config defaults in code and in the shipped `etc/SARndbox.cfg` differ** for several keys (e.g. `abyssGame` code `false` `Sandbox.cpp:969`, cfg `true`; `crustEnabled` code `true` `:915`, cfg `false`; `rdStepsPerFrame` 10 vs 14).
   A rewrite must pick the shipped-cfg values as the behaviour to preserve, not the code defaults.
6. **The installed machine hard-codes absolute paths in surfaces a rewrite must replace:** `etc/vrui-app-SARndbox.cfg` points at `/home/robert/src/arsandbox-shadertoy/bin/*.sh` (9 lines), scripts write state to `/tmp/arsandbox-*`, `bin/sarnd` probes `~/src/arsandbox-5.1`.
7. **Shader count:** the brief says 36 files in `share/Shaders/`; there are **35** `.fs/.vs` at top level (`ls share/Shaders/*.fs share/Shaders/*.vs | wc -l`) plus **13** toy `.fs` under `Shadertoys/` and a README.

---

## 1. External library use by subsystem

### 1.1 Overview by executable

| executable (`makefile`) | files | lines now | libraries (makefile:`PACKAGES`) |
|---|---:|---:|---|
| SARndbox | 74 | 24203 | `MYKINECT MYVIDEO MYGLMOTIF MYIMAGES MYGLSUPPORT MYGLWRAPPERS MYIO TIFF` + base |
| SARndboxClient | 21 | 4609 | `MYGLSUPPORT MYGLWRAPPERS` + base |
| CalibrateProjector | 2 | 948 | `MYKINECT MYIO` + base |

`PACKAGES = MYVRUI MYGLGEOMETRY MYGEOMETRY MYMATH MYCOMM MYTHREADS MYMISC GL` (`makefile:88`); SARndbox adds `MYKINECT MYVIDEO MYGLMOTIF MYIMAGES MYGLSUPPORT MYGLWRAPPERS MYIO TIFF` (`makefile:219`);
CalibrateProjector adds `MYKINECT MYIO` (`makefile:175`); SARndboxClient adds `MYGLSUPPORT MYGLWRAPPERS` (`makefile:239`). Non-Vrui third-party library: **libtiff** (`PropertyGridCreator.cpp:39` `#include <tiffio.h>`, used at `:395-403` to save the roughness/absorption grid).
`SARndboxClient` (remote viewer, 4,609 lines) and `CalibrateProjector` (one-time tool) are separate programs from the exhibit app and need their own porting decision.

### 1.2 Include counts (exact) and qualified-name counts (lower bound), all root files

```
$ grep -hoE '^#include <[A-Za-z]+/' *.cpp *.h *.icpp | sort | uniq -c | sort -rn
    179 GL/        50 Geometry/   44 Vrui/    41 Misc/   24 Kinect/   17 Math/
     16 IO/        14 Threads/    12 GLMotif/  7 Comm/    5 Images/    2 sys/     1 Video/   1 Realtime/
$ for ns in Vrui GLMotif Misc Geometry Math IO Threads Comm Kinect Images Video Realtime; do
    echo "$ns $(grep -hoE "\b$ns::[A-Za-z_0-9]+" *.cpp *.h *.icpp | wc -l)"; done
```

| namespace | qualified tokens | root files that include it |
|---|---:|---:|
| Vrui | 328 (SARndbox 190, SARndboxClient 104, CalibrateProjector 34; by lines: SandboxClient.cpp 61, Sandbox.cpp 68, LocalWaterTool.cpp 19) | 13 |
| Geometry | 111 | 15 |
| Math | 180 | 10 |
| Misc | 108 | 22 |
| GLMotif | 106 (all in Sandbox.cpp/.h) | 2 |
| Kinect | 85 | 10 |
| Images | 49 (42 are `Images::RGBImage` debug drawing in `HandExtractor.cpp`, first at :78, last at :884) | 3 |
| IO | 46 | 11 |
| Threads | 33 | 7 |
| Comm | 8 | 6 |
| Realtime | 1 (`Sandbox.cpp:4847`) | 1 |
| Video | 0 qualified; `Video/LensDistortion.h` included at `DepthImageRenderer.cpp` | 1 |

Per-file matrix (generated with `python3 -I` over the same regexes; blank = 0):

| file | Vrui | GLMotif | Misc | Geometry | Math | IO | Threads | Comm | Kinect | Images | Video | Realtime | GL incl |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| AbyssSpriteAtlas.cpp |  |  |  |  |  |  |  |  |  | 2 |  |  |  |
| AbyssSpriteAtlas.h |  |  |  |  |  |  |  |  |  |  |  |  | 1 |
| BitSink.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| BitSource.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| Bits.h |  |  | 1 |  |  |  |  |  |  |  |  |  |  |
| CalibrateProjector.cpp | 23 |  | 8 | 4 | 30 | 7 |  | 1 | 24 |  |  |  | 3 |
| CalibrateProjector.h | 11 |  |  | 4 | 1 |  | 1 |  | 11 |  |  |  |  |
| CrustField.cpp |  |  |  |  |  |  |  |  |  |  |  |  | 8 |
| CrustField.h |  |  |  |  |  |  |  |  |  |  |  |  | 4 |
| DepthImageRenderer.cpp |  |  |  |  |  |  |  |  | 3 |  |  |  | 10 |
| DepthImageRenderer.h |  |  |  |  |  |  |  |  | 5 |  |  |  | 4 |
| ElevationColorMap.cpp |  |  | 5 |  | 6 | 2 |  |  |  |  |  |  | 2 |
| ElevationColorMap.h |  |  |  |  |  |  |  |  |  |  |  |  | 3 |
| FrameFilter.cpp |  |  |  | 3 | 1 |  | 3 |  | 4 |  |  |  |  |
| FrameFilter.h |  |  | 1 |  |  |  | 3 |  | 6 |  |  |  |  |
| GlobalWaterTool.cpp | 7 |  |  |  |  |  |  |  |  |  |  |  |  |
| GlobalWaterTool.h | 10 |  |  |  |  |  |  |  |  |  |  |  |  |
| HandExtractor.cpp |  |  | 2 | 28 | 29 |  | 3 |  | 2 | 44 |  |  |  |
| HandExtractor.h |  |  | 2 |  |  |  | 3 |  | 3 | 1 |  |  |  |
| HuffmanBuilder.cpp |  |  | 2 |  |  |  |  |  |  |  |  |  |  |
| HuffmanDecoder.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| HuffmanEncoder.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| InterFrameCompressor.cpp |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| InterFrameCompressor.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| InterFrameDecompressor.cpp |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| InterFrameDecompressor.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| IntraFrameCompressor.cpp |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| IntraFrameCompressor.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| IntraFrameDecompressor.cpp |  |  |  |  |  | 1 |  |  |  |  |  |  |  |
| IntraFrameDecompressor.h |  |  |  |  |  | 2 |  |  |  |  |  |  |  |
| LocalWaterTool.cpp | 39 |  | 1 | 2 | 17 |  |  |  |  |  |  |  | 3 |
| LocalWaterTool.h | 12 |  | 1 |  |  |  |  |  |  |  |  |  | 2 |
| PhysarumField.cpp |  |  |  |  |  |  |  |  |  |  |  |  | 3 |
| PhysarumField.h |  |  |  |  |  |  |  |  |  |  |  |  | 3 |
| Pixel.h |  |  | 1 |  |  |  |  |  |  |  |  |  |  |
| PropertyGridCreator.cpp |  |  | 3 | 2 |  |  |  |  | 5 | 2 |  |  | 9 |
| PropertyGridCreator.h |  |  |  |  |  |  |  |  | 3 |  |  |  | 2 |
| ReactionField.cpp |  |  |  |  |  |  |  |  |  |  |  |  | 8 |
| ReactionField.h |  |  |  |  |  |  |  |  |  |  |  |  | 4 |
| RemoteClient.cpp |  |  | 10 | 2 | 18 |  |  | 1 |  |  |  |  |  |
| RemoteClient.h |  |  |  | 3 |  |  | 1 | 2 |  |  |  |  |  |
| RemoteServer.cpp | 11 |  | 11 | 1 | 3 |  | 4 | 1 |  |  |  |  | 5 |
| RemoteServer.h | 3 |  |  |  |  |  | 7 | 2 |  |  |  |  | 1 |
| SandSculptTool.cpp | 13 |  |  |  |  |  |  |  |  |  |  |  |  |
| SandSculptTool.h | 10 |  |  |  |  |  |  |  |  |  |  |  |  |
| Sandbox.cpp | 80 | 82 | 25 | 21 | 57 | 7 |  | 1 | 10 |  |  | 1 | 11 |
| Sandbox.h | 5 | 24 | 4 | 3 | 1 |  | 4 |  | 8 |  |  |  | 5 |
| SandboxClient.cpp | 84 |  | 9 | 10 | 8 |  | 2 |  |  |  |  |  | 17 |
| SandboxClient.h | 20 |  |  | 1 |  |  | 2 |  |  |  |  |  | 6 |
| Shader.cpp |  |  | 2 | 15 |  |  |  |  |  |  |  |  |  |
| Shader.h |  |  |  |  |  |  |  |  |  |  |  |  | 2 |
| ShaderHelper.cpp |  |  |  |  |  |  |  |  |  |  |  |  | 4 |
| ShaderHelper.h |  |  |  |  |  |  |  |  |  |  |  |  | 2 |
| ShadertoyAdapter.cpp |  |  | 6 |  |  |  |  |  |  |  |  |  | 7 |
| ShadertoyAdapter.h |  |  |  |  |  |  |  |  |  |  |  |  | 4 |
| SurfaceRenderer.cpp |  |  | 10 | 2 |  | 8 |  |  |  |  |  |  | 13 |
| SurfaceRenderer.h |  |  | 1 | 1 |  | 2 |  |  | 1 |  |  |  | 3 |
| TextureTracker.cpp |  |  |  |  |  |  |  |  |  |  |  |  | 3 |
| TextureTracker.h |  |  |  |  |  |  |  |  |  |  |  |  | 1 |
| Types.h |  |  | 2 | 5 |  |  |  |  |  |  |  |  |  |
| WaterRenderer.cpp |  |  |  | 2 |  |  |  |  |  |  |  |  | 7 |
| WaterRenderer.h |  |  |  |  |  |  |  |  |  |  |  |  | 4 |
| WaterTable2.cpp |  |  |  |  | 9 |  |  |  |  |  |  |  | 11 |
| WaterTable2.h |  |  | 1 | 2 |  |  |  |  |  |  |  |  | 4 |
| **total (all .cpp/.h/.icpp in root)** | **328** | **106** | **108** | **111** | **180** | **46** | **33** | **8** | **85** | **49** | **0** | **1** | **179** |

### 1.3 Vrui (app loop, tool/plugin system, navigation, UI shell) — `Vrui::`

Verify: `grep -hoE 'Vrui::[A-Za-z_]+(::[A-Za-z_]+)?' *.cpp *.h *.icpp | sort | uniq -c | sort -rn`.

| job in this app | classes / functions used (count) | examples |
|---|---|---|
| **App loop** | `Vrui::Application` base (`Sandbox.h:96`), overrides `frame` `display` `resetNavigation` `eventCallback` `initContext` `toolDestructionCallback` (`Sandbox.h:478-485`); entry `VRUI_APPLICATION_RUN(Sandbox)` (`Sandbox.cpp:5252`); `Vrui::getApplicationTime` ×29, `getFrameTime` ×11, `getCurrentFrameTime` ×1 | `Sandbox.cpp:2426` (frame clock), `:4839` (`totalTimeStep=getFrameTime()*waterSpeed`) |
| **Cross-thread wake-up** | `Vrui::requestUpdate` ×6 (camera-thread to main loop), `Vrui::scheduleUpdate` ×3, `getNextAnimationTime` ×1 | `Sandbox.cpp:253` (filter thread posts a frame), `:4786` and `:4800` (30 Hz keep-alive, added to cure a freeze, commit d1518c8) |
| **Tool/plugin system** | `Vrui::Tool`, `ToolFactory` ×20, `GenericToolFactory` ×10, `ToolManager` ×6, `ToolInputAssignment` ×10, `ToolManager::defaultToolFactoryDestructor` ×5, `InputDevice::ButtonCallbackData` ×12, `Application::Tool<T>`, `Application::EventID`, `addEventTool` | 3 tools registered in `Sandbox.cpp:1748-1750` (`GlobalWaterTool` "Manage Water", `LocalWaterTool`, `SandSculptTool`); `CalibrateProjector::CaptureTool` `CalibrateProjector.cpp:152-156`; 12 event tools `Sandbox.cpp:1751-1767` |
| **Input/navigation** | `getInverseNavigationTransformation` ×10, `getNavigationTransformation` ×2, `setNavigationTransformation` ×3, `goToNavigationalSpace` ×3, `NavTransform` ×7 (+`translate`, `rotate`, `scale`, `translateFromOriginTo`), `getMeterFactor` ×8, `getInchFactor` ×2, `getUpDirection` `getForwardDirection` `getDisplayCenter` `getDisplaySize`, `calcFloorPoint`, `getPointPickDistance`, `Ray` | tool picking in `LocalWaterTool.cpp:121-122,181-182`, `SandSculptTool.cpp:85`; `resetNavigation` `Sandbox.cpp:5118-5130` centres the box in the window |
| **Windows/viewers/lights** | `DisplayState` ×3 (`getDisplayState`), `VRWindow`, `VRScreen`, `getNumWindows` `getWindow` (per-window RenderSettings, `-wi`), `Viewer` `getMainViewer` `getNumViewers`, `Lightsource` `LightsourceManager` | `Sandbox.cpp:4811-4817` (window index lookup in `display`), `CalibrateProjector.cpp:505` |
| **Scalar/vector typedefs** | `Vrui::Scalar` ×27, `Vector` ×17, `Point` ×7, `Rotation::{rotateZ,rotateFromTo,fromBaseVectors,identity}`, `ONTransform` ×5, `PTransform` | `Sandbox.h` member types; `RemoteServer.h:110` |
| **UI shell hooks** | `setMainMenu` (`Sandbox.cpp:1743`), `getWidgetManager` ×4 (`:418`), `popupPrimaryWidget`, `getUiStyleSheet` (`:505`), `inhibitScreenSaver` (`:1790`), `getCoordinateManager` (`:1793`), `setBackplaneDist` | |
| **Surface navigation (client only)** | `SurfaceNavigationTool`, `TransparentObject` (4), `AlignmentData` | `SandboxClient.cpp:111` (TeleportTool) |

Vrui services used with **no qualified call in the repo** (supplied by the Vrui binary): X11/GLX window creation, mouse/keyboard input adapter, command-line parsing of Vrui flags, per-user config lookup (`~/.config/Vrui-14.1/Applications/SARndbox.cfg`, KB §7),
`ScriptExecutorTool` (named only in `etc/vrui-app-SARndbox.cfg:49`), and Vrui's own tool-class numbering `VruiApplicationEventToolClass<N>`.

### 1.4 GLMotif (menus/dialogs) — `GLMotif::`, only in `Sandbox.cpp/.h`

106 qualified tokens: `TextFieldSlider` ×30, `RowColumn` ×14, `TextField` ×10, `Button` ×10, `Label` ×9, `RadioBox` ×5, `PopupWindow` ×5, `PopupMenu` ×5, `ToggleButton` ×4, `Margin` ×4, `FileSelectionDialog` ×4, `Menu` ×2, `StyleSheet`, `FileSelectionHelper`.
The whole UI is two pieces: main menu `createMainMenu` `Sandbox.cpp:470-501` (Pause Topography toggle; Show Water Simulation Control; Load/Save Grid Properties… via `FileSelectionHelper`) and the water dialog `createWaterControlDialog` `:503-660`
(sliders: Snow Line, Snow Melt, Speed 0.001-10, Max Steps 0-200, Attenuation 0.001-1, Roughness 0-0.1 + Apply, Absorption -1..1 + Apply; a Frame Rate read-out `:574`/`:4792`; a Water Mode radio box traditional/engineering).
Includes: `GLMotif/{FileSelectionHelper,Label,Margin,Menu,PopupMenu,PopupWindow,RadioBox,StyleSheet,TextField,TextFieldSlider,ToggleButton,WidgetManager}.h`.
Also GL text: `GL/GLFont.h` + `GL/GLLabel.h` for the world-name overlay (`Sandbox.cpp` `worldLabel`, KB §4o); font name `HelveticaBoldUpright` is a Vrui resource under `/usr/local/share/Vrui-14.1/GLFonts`.

### 1.5 Misc — config parsing, errors, callbacks, fixed-size types

`Misc::createFunctionCall` ×23 + `FunctionCall` ×5 + `CallbackData` ×6 (member-function callbacks everywhere: `Sandbox.cpp:1416`, `:492`, `FrameFilter.cpp`, `HandExtractor.cpp`, `WaterTable2.h`);
`Misc::makeStdErr` ×12 + `formattedConsoleError/Warning/UserError/LogNote/LogWarning` ×14 (error reporting, `Shader.cpp`, `ShadertoyAdapter.cpp`); `Misc::UInt32/UInt16/Float32/Float64` ×22 (wire formats, `Pixel.h`, `Bits.h`);
`Misc::ConfigurationFile` / `ConfigurationFileSection` + value coders `StandardValueCoders.h`, `ArrayValueCoders.h`, `MathValueCoders.h` (`Sandbox.cpp:46-60`, `:818-819`; 143 `./key` reads, section 2.3);
`Misc::LittleEndian` ×2 (`Sandbox.cpp:211` projector matrix); `Misc::PriorityHeap` ×1 (`HuffmanBuilder.cpp`); `Misc::Rect`/`Size` (`Types.h`, `SurfaceRenderer.h`); `Misc::FixedArray` ×2 (waveColor); `Misc::hasCaseExtension` ×1 (`ElevationColorMap.cpp`, `.cpt` detection); `Misc::SelfDestructPointer`.

### 1.6 Geometry / Math — transforms, planes, calibration math

`Geometry::` ×111: `dist` ×24, `mid` ×14, `invert` ×14, `Point` `Vector` `Plane` ×6 `Box` ×5 `ProjectiveTransformation` ×5 `OrthonormalTransformation` ×5 `OrthogonalTransformation` ×3 `AffineTransformation`, `LinearUnit` ×4, `Ray` ×2, `cross`, `mag`, `normal`, `affineCombination`.
Jobs: camera-to-box transform from `BoxLayout.txt` (`Sandbox.cpp:1268-1300`), depth projection / intrinsics (`DepthImageRenderer.h`, `SurfaceRenderer.h`), hand geometry (`HandExtractor.cpp`), tool rays (`LocalWaterTool.cpp:121`), `Geometry::Plane::project/normalize` (`Sandbox.cpp:1279-1285`).
`Math::` ×180: `floor` ×24 `sqr` ×19 `clamp` ×17 `sin`/`cos` ×16 `Interval` ×15 `sqrt` ×12 `Matrix` ×12 `max` ×10 `Constants` ×9 `abs` ×9 `div2` ×6; `Math::Matrix` is used only for the projector homography (`CalibrateProjector.cpp:584-690`, `jacobiIteration` at `:689`).
All of these have direct std equivalents except `Math::Matrix::jacobiIteration` (12×12 symmetric eigen-solve, `CalibrateProjector.cpp:643-689`) and the Geometry transform algebra, which any rewrite replaces by a linear-algebra library.

### 1.7 GL wrappers and OpenGL entry points — `GL/`

`GL/` includes: 179 lines (list in 4.5). Wrapper classes used: `GLObject` (12 headers derive `public GLObject`: Sandbox, SurfaceRenderer, WaterTable2, DepthImageRenderer, WaterRenderer, CrustField, ReactionField, PhysarumField, ShadertoyAdapter, PropertyGridCreator, LocalWaterTool, SandboxClient),
`GLContextData` (134 token uses: per-GL-context `DataItem` created in `initContext`, e.g. `Sandbox.cpp:5245`, `WaterTable2.cpp:505`), `GLLightTracker`, `GLMaterial`, `GLColorMap`, `GLTransformationWrappers.h` / `GLGeometryWrappers.h` (overloads of `glLoadMatrix`/`glVertex` for Geometry types), `GLVertexArrayParts`, `GLGeometryVertex`, `GLSphereRenderer`/`GLCylinderRenderer`/`GLModels` (client only), and extension loaders `GL/Extensions/GL*.h`.
Raw GL calls in `*.cpp` (measured with `grep -o`): 29 `glBegin`; 109 `glVertex/glColor/glTexCoord/glNormal` calls; 71 matrix-stack calls (`glLoadMatrix|MultMatrix|PushMatrix|PopMatrix|MatrixMode|LoadIdentity|Translate|Scale|Rotate|Ortho|Frustum`); 41 `glPushAttrib/glPopAttrib`; 72 `gl*EXT(` calls (framebuffer object). All fixed-function/compatibility-profile; see section 4.

### 1.8 IO / Threads / Comm / Kinect / Images / Video / Realtime

| namespace | what | where |
|---|---|---|
| `IO::` ×46 | `IO::openFile`/`FilePtr` ×16 (binary + text files, endianness control), `IO::ValueSource` (text parsing of `BoxLayout.txt`, `.cpt`; `Sandbox.cpp:1272`, `ElevationColorMap.cpp`), `IO::CSVSource` (tie-point file, `CalibrateProjector.cpp:313`), `IO::File` (bit I/O in the compressors: `BitSink.h`, `BitSource.h`), **`IO::FileMonitor` ×10** (shader hot reload: `SurfaceRenderer.h:83`, `.cpp:810-817`, polled `:1094`) | see 3 and 5 |
| `Threads::` ×33 | `TripleBuffer` ×7, `MutexCond` ×8, `Thread` ×3, `Mutex` ×3, `EventDispatcher` ×11 + `EventDispatcherThread` ×1 (remote server/client sockets) | `FrameFilter.h:54-72`, `HandExtractor.h:86-110`, `RemoteServer.h:105-113`, `Sandbox.h:150,225` (section 5) |
| `Comm::` ×8 | `ListeningTCPSocket`, `TCPPipe` / `openTCPPipe` (remote streaming, Kinect-server client `Sandbox.cpp:1230`), `OpenPipe.h` (included, `CalibrateProjector.cpp`, `Sandbox.cpp`), `ignorePipeSignals` (`RemoteServer.cpp:297`, POSIX SIGPIPE) | TCP port 26000 default (`Sandbox.cpp:1021-1030`) |
| `Kinect::` ×85 | `FrameBuffer` ×30, `FrameSource` ×19 (`getIntrinsicParameters` `Sandbox.cpp:1266`, `DepthCorrection::PixelCorrection`), `DirectFrameSource` + `openDirectFrameSource(cameraIndex,false)` (`:1238`), `FileFrameSource` (`-f`, `:1205`), `MultiplexedFrameSource::create(openTCPPipe)` (`-p`, `:1230`), `DiskExtractor` ×14 + `Camera` + `ProjectorType` (CalibrateProjector only), `MeshBuffer` | depth-camera input; the repo never touches USB/Kinect driver code |
| `Images::` ×49 | `readGenericImageFile` / `BaseImage` (abyss atlas PNG `AbyssSpriteAtlas.cpp:95`; roughness/absorption grid load `PropertyGridCreator.cpp`), `RGBImage` (HandExtractor debug canvas) | image I/O |
| `Video::LensDistortion` | depth lens undistortion polynomial type (`DepthImageRenderer.cpp`, via `Kinect::FrameSource::IntrinsicParameters`, `FrameSource.h:137-150` installed header) | calibration math |
| `Realtime::TimePointMonotonic` | benchmark timer only (`Sandbox.cpp:4847`) | `SARNDBOX_BENCH` |

### 1.9 POSIX / libc calls outside the libraries

Headers: `<sys/types.h> <sys/stat.h> <unistd.h> <fcntl.h>` (`Sandbox.cpp:28-31`) and `<tiffio.h>`; nothing else under `sys/` (`grep -nE '^#include <(sys/|unistd|fcntl|signal|pthread|termios)' *.cpp *.h *.icpp`).
Calls: `open(...,O_RDWR|O_NONBLOCK)` + `fstat` + `S_ISFIFO` on the control pipe (`Sandbox.cpp:1773-1784`), `read` (`:3523`), `close` (`:1783`, `:1848`), `system(cmd+" >/dev/null 2>&1 &")` to run world scripts (`:2249`, via `/bin/sh`), `getenv` ×3 (`:2972` `SARNDBOX_ABYSS_DEBUG`, `:4842` `SARNDBOX_BENCH`, `:4846` `SARNDBOX_WATER_OVERRUN`), `strcasecmp` ×62 (`grep -o strcasecmp *.cpp *.h *.icpp | wc -l`; 33 flag branches `Sandbox.cpp:1019-1185`, `isToken` `:1900`, enum parsers `:1905-1957`, 9 in CalibrateProjector), `ssize_t`.
`__PRETTY_FUNCTION__` ×14 in 7 files (`grep -c __PRETTY_FUNCTION__ *.cpp *.h`).

### 1.10 Application-level dependencies per subsystem (who calls what)

| subsystem (files) | Vrui/GL/Kinect/etc. dependency | portable? |
|---|---|---|
| Frame filter (`FrameFilter.cpp` 365) | `Kinect::FrameBuffer`, `Threads::{Thread,MutexCond,TripleBuffer}`, `Misc::FunctionCall`, `Geometry` | numeric core is plain C++ |
| Hand extraction (`HandExtractor.cpp` 987, `FindBlobs.*`) | same + `Images::RGBImage` debug | blob/contour code is plain C++ |
| Fistbump/halos/hearts/eggs (`HandTracker`, `FistBumpDetector`, `Shockwave`, `EggTriggers`) | none (pure logic, unit-tested without Vrui: `tests/run_tests.sh:1-30`) | yes |
| Abyss game (`AbyssGame` 2,708 + `NavField` + sprites) | none except `AbyssSpriteAtlas` (`Images`, GL) | logic yes |
| Physarum (`PhysarumSim` CPU) / `PhysarumField` (GL texture upload) | sim none; field = GLObject | sim yes |
| GPU fields (`WaterTable2`, `CrustField`, `ReactionField`, `PhysarumField`, `ShadertoyAdapter`, `DepthImageRenderer`, `SurfaceRenderer`, `PropertyGridCreator`) | `GLObject`/`GLContextData`, EXT_framebuffer_object, ARB shader objects, `Shader`/`TextureTracker` (local helpers) | GL-version rewrite |
| Remote streaming (`RemoteServer`, `RemoteClient`, `SandboxClient`, compressors) | `Comm`, `Threads::EventDispatcher`, `Misc::SizedTypes`, `IO::File` | wire format portable (3.9) |
| Calibration (`CalibrateProjector`) | Vrui app + Kinect `DiskExtractor` + `Math::Matrix` | needs a camera API |

---

## 2. Runtime surfaces a rewrite must keep or consciously replace

### 2.1 Control-pipe commands

**Transport.** FIFO named by `-cp <path>` or cfg `controlPipeName` (`Sandbox.cpp:998`, `:1185`); the app opens it `O_RDWR|O_NONBLOCK` (`:1773`; read-write so the app is its own writer and never sees EOF), rejects non-FIFOs (`:1780`).
Once per `frame()` it does **one** `read()` of up to 1,023 bytes (`:3519-3523`), appends to `controlPipeCarry`, processes only complete lines (`:3527-3541`; >16,384 bytes without newline is discarded), tokenises on whitespace (`tokenizeLine` `:1862`) and matches **case-insensitively** (`isToken` `:1898`, `strcasecmp`).
Unknown commands print `Unrecognized control pipe command <name>` on stderr (`:4748`). No replies except `ping` (stderr `pong [token]`, `:4509-4516`). Bad arg counts print `Wrong number of arguments for <cmd> control pipe command`. At most ~1 KB of commands per frame, so scripts sleep 0.12 s between commands (`bin/world-lib.sh:13-15`).
Count: `grep -cE 'isToken\(tokens\[0\],' Sandbox.cpp` = 75 branches; 77 distinct names (two aliases: `slimeColor` `:4586`, `crustSuppress` `:4607`).
All handlers live in `Sandbox::frame()`, file `Sandbox.cpp`, lines below. `n` = argument count after the verb.

| command | args | line | notes |
|---|---|---:|---|
| snowLine | `<cm>` | 3554 | clamped through slider, then `waterTable->setSnowLine` |
| snowMelt | `<v>` | 3571 | same |
| waterSpeed | `<v>` | 3588 | sets `waterSpeed` + slider |
| waterMaxSteps | `<n>` | 3599 | |
| waterMode | `traditional\|engineering` | 3610 | |
| waterAttenuation | `<v>` | 3636 | |
| waterRoughness / waterAbsorption | `<v>` | 3649 / 3671 | |
| rainStrength | `<v>` | 3662 | |
| evaporationRate | `<v>` | 3684 | positive = deposit (scripts send negated, `world-lib.sh:37`) |
| waterColor / waterReflectionColor | `<r g b>` | 3695 / 3713 | floats 0-1; red-dominant colour switches lava shading |
| colorCycle | `<0\|1> [speed]` · `<speed>` · `<speed> <decaySec>` | 3731 | three forms, `:3737-3777` |
| waveBurst | `[strength]` | 3783 | centre shockwave (visual only) |
| heartsBurst | `[x y]` | 3809 | n = 0 or 2 |
| addWater / addWaterGentle | `<delta>` | 3831 / 3844 | adds to persistent `globalWaterRate`; gentle ×0.5 |
| colorMap | `<file.cpt>` | 3857 | reloads every window's colour map |
| worldLabel | `<text…>` | 3876 | 7 s overlay; no-arg hides |
| worldReset | – | 3906 | resets shockwaves, rd, crust, physarum, abyss, water, sculpt layer |
| waterClear | – | 3959 | |
| heightMapPlane | `<a b c d>` | 3965 | |
| useContourLines / contourLineSpacing | `on\|off` / `<cm>` | 3984 / 4002 | |
| dippingBed / foldedDippingBed / dippingBedThickness | `off` or `<a b c d>` / 5 numbers / `<v>` | 4022 / 4049 / 4068 | |
| toy | `on\|off` | 4082 | |
| toyLoad / toyReload | `<stem>` / – | 4094 / 4106 | stem → `share/Shaders/Shadertoys/<stem>.fs` |
| toyOpacity / toyElev / toyBlend / toyMouse | `<0..1>` / `<min> <max>` / mode / mode | 4118 / 4137 / 4158 / 4170 | blend: add screen mix multiply portal softlight warp (`Sandbox.cpp:1905-1917`); mouse: center cursor hand fist |
| toyChannel / toyMask / toyEvery | `<0-3> <src>` / `<lo> <hi>` (stub) / `<n>` | 4182 / 4200 / 4212 | src: none noise bathymetry water reaction physarum previous |
| crust / crustReset | `on\|off` / – | 4231 / 4241 | |
| crustBand / crustBloomTime / crustDisturb / crustSlimeSuppress | `<centre> <width>` / `<s>` / `<cm>` / `<w>` | 4246 / 4263 / 4273 / 4283 | |
| rd | `on\|off` | 4293 | |
| rdSeed / rdClear | `[x y [r]]` / – | 4305 / 4324 | |
| rdRegime | `invert` or `custom <6 numbers>` | 4329 | |
| rdRestart | `<count> <radius>` | 4350 | radius <1 = fraction of grid |
| rdColor | 9 numbers (body/rim/accent) | 4381 | |
| rdInvert | – | 4406 | |
| rdRange / rdSpeed | `<loCm> <hiCm>` / `<n>` | 4419 / 4433 | |
| rdTrailFeed / rdGraze / rdSnapshotEvery | `<w>` / `<r>` / `<n>` | 4449 / 4469 / 4489 | physarum→reaction coupling |
| ping | `[token]` | 4509 | stderr `pong` |
| physarum / physarumClear / physarumSeed | `on\|off` / – / `<x> <y>` | 4518 / 4526 / 4531 | |
| physarumSense / physarumPreset | `<w>` / `[0-3]` | 4546 / 4565 | preset table 4 rows `:4570-4575` |
| physarumColor (=slimeColor) | 6 numbers | 4586 | |
| physarumCrustSuppress (=crustSuppress) | `<w>` | 4607 | |
| abyss / abyssSprites | `on\|off` | 4614 / 4631 | |
| abyssReset / spawnWhale / spawnKraken | – | 4640 / 4673 / 4678 | |
| whaleControl | `<dx> <dy>` | 4645 | joystick steering |
| abyssSeaLevel | `<cm> [draftCm]` | 4658 | |
| sculptAt / sculptReset | `<px> <py> <deltaCm> [radiusCm]` / – | 4683 / 4698 | |
| eggs | `on\|off` · `on\|off <id>` · `only <id>` | 4708 | needs `eggsEnabled` engine |
| eggStatus / eggFire | – / `<0-4>` | 4732 / 4742 | |

Reproduce the list: `grep -oE 'isToken\(tokens\[0\],"[A-Za-z]+"\)' Sandbox.cpp | sort -u | wc -l` → 77 names.
Not in the pipe although the KB lists them: none missing; the KB's `waveBurst`, `colorCycle` rows match. Commands the KB omits: `heartsBurst`, `toyElev`, `worldReset`, `waterClear`, `rdColor`, `rdInvert`, `rdRegime`, `rdRestart`, `physarum*`, `abyssSprites`, `whaleControl`, `addWaterGentle`.

### 2.2 Command-line flags (`SARndbox`)

Parsed in `Sandbox::Sandbox` `Sandbox.cpp:1019-1185` (33 branches: `grep -cE 'strcasecmp\(argv\[i\]\+1,"' Sandbox.cpp` = 33), usage text `:668-770`. Flags are `-name`, matched case-insensitively; Vrui consumes its own flags first.
`-h` · `-remote [port=26000]` · `-c <camera index>` · `-f <frame file prefix>` (reads `<prefix>.color/.depth`, `:1198-1205`) · **`-p <host[:port]>` (parsed `:1039`, handled `:1207-1233`, missing from `printUsage`)** · `-s <scale=100>` · `-slf <layout file>` · `-er <min> <max>` · `-hmp <x y z offset>` · `-nas <n=30>` · `-sp <minSamples maxVariance>` · `-he <hysteresis=0.1>` · `-wts <w h>=640 480` · `-ws <speed maxSteps>=1.0 30` · `-wmts <min timestep>` · `-weng` · `-rer <min max>` · `-rs <rain=0.25>` · `-sl <snow line>` · `-sm <snow melt=0.0625>` · `-evr <evaporation>` · `-wi <window index>` · `-fpv [projector matrix file]` · `-nhs` / `-uhs` · `-nhm` / `-uhm [colour map]` · `-ncl` / `-ucl [spacing=2.0]` · `-rws` / `-rwt` · `-wo <opacity=2.0>` · `-cp <control pipe>`.
`CalibrateProjector` (`CalibrateProjector.cpp:172-240`): `-h -slf -r <host> <port> -c -s <w h> -tp <nx ny> -bmd -tpf <tie point csv> -pmf <matrix file>`.
`tools/synth-kinect <seconds> <prefix> <scene>` (positional, `synth-kinect.cpp`). Production invocation: `bin/launch-exhibit.sh:46` `./bin/SARndbox -uhm -cp bin/pipe.fifo` (no `-fpv`, no `-uhs`); synth: `tools/run-synth.sh:220` `./bin/SARndbox -f "$PFX" -uhm -slf "$DIR/$PFX-boxlayout.txt" -cp bin/pipe.fifo`.
Environment variables read by the app: `SARNDBOX_BENCH`, `SARNDBOX_WATER_OVERRUN`, `SARNDBOX_ABYSS_DEBUG` (`Sandbox.cpp:4842,4846,2972`).

### 2.3 `etc/SARndbox.cfg` keys

File read at `Sandbox.cpp:818-819` (`Misc::ConfigurationFile` section `/SARndbox`; path `CONFIG_CONFIGDIR/SARndbox.cfg` from the generated `Config.h`). **143 distinct `./key` strings** (`grep -oE '"\./[A-Za-z0-9_]+"' Sandbox.cpp | sort -u | wc -l`), plus the nested `Camera` section passed to `Kinect::DirectFrameSource::configure` (`Sandbox.cpp:1239-1240`; shipped keys `compressDepthFrames true`, `smoothDepthFrames false`, `etc/SARndbox.cfg` end).
Table: `key=code default @line`. Defaults are the `retrieveValue` fallbacks; the shipped file overrides many (3 divergences listed in section 0).
Keys that exist in code but are **not mentioned anywhere in the shipped `etc/SARndbox.cfg`** (`grep -w`): cameraConfiguration cameraIndex controlPipeName crustBandCenter crustBandWidth crustBloomTime crustDisturbThreshold crustSlimeSuppress crustSuppress demDistScale elevationRange evaporationRate globalWaterAddRate globalWaterDrainRate heartsCenterRadius heartsCooldownSec heartsDurationSec heartsEnabled heartsFistConfidence heartsGroupRadius heartsHoldSec heartsMinFists heartsOpacity heightMapPlane hysteresis maxVariance minNumSamples numAveragingSlots physarumCrustSuppress rainElevationRange sandboxLayoutFileName shadertoyWaterFlowScale shadertoyWaterMaxDepth snowLine snowMelt waterMaxSteps waterMinTimeStep waterSpeed waterTableSize worldAutoCycle worldColorCycleDecaySec worldColorCycleMaxSpeed worldCycleIntervalSec worldNextCommand worldPrevCommand.
Note `worldAutoCycle` defaults **true**, 300 s (`:991-992`) and then spawns `bin/next-world.sh` via `system()`.
`demDistScale` (`:876`) is read but the DEM tool that used it was deleted from the fork (`git diff --stat aa83088 HEAD` shows `DEM.cpp`, `DEMTool.cpp`, `BathymetrySaverTool.cpp`, `RainMaker.cpp` removed), so it has no consumer in the root files.
Values in the shipped file that differ from code defaults: `abyssGame true`, `abyssCreatureSize 14` (code 16), `abyssBorderCells 22` (code 6), `abyssWhaleDraft 0.0` (code 2.0), `squidDepthThreshold -3.0` (code -12), `squidRespawnMin/Max 40/60` (code 120/180), `waterEdgeWalls true` (code false), `crustEnabled false`, `rdTerrainAdapt false`, `rdStepsPerFrame 14` (code 10), `rdElevMin -10 / rdElevMax 14` (code -5 / 20), `rdAutoSeedIntervalSec 0.0` (code 12), `physarumEnabled false` (code true), `handHalos false`, `waveWaterStrength 0.0` (code 0.1), `shadertoyBlend warp`, `shadertoyOpacity 1.0`.

```
cameraIndex=0 @820
cameraConfiguration="Camera" @821
scaleFactor=100.0 @822
sandboxLayoutFileName=sandboxLayoutFileName @826
elevationRange=-1000.0,1000.0 @827
heightMapPlane=- @831
numAveragingSlots=30 @832
minNumSamples=10 @833
maxVariance=2 @834
hysteresis=0.1f @835
waterSpeed=1.0 @838
waterMaxSteps=30U @839
waterMinTimeStep=0.0f @840
waterAmortizeCfl=true @841
waterEdgeWalls=false @842
rainElevationRange=-1000.0,1000.0 @843
rainStrength=0.25f @844
globalWaterAddRate=0.25f @845
globalWaterDrainRate=2.0f @846
snowLine=1000.0 @847
snowMelt=0.0625 @848
evaporationRate=0.0 @849
waterRoughness=0.0 @850
waterAbsorption=0.0 @851
shadertoyEnabled=false @853
shadertoyShader="Template" @854
shadertoyWidth=640U @855
shadertoyHeight=480U @856
shadertoyOpacity=0.65f @857
shadertoyBlend="screen" @858
shadertoyMouse="center" @859
shadertoyChannel0="noise" @860
shadertoyChannel1="bathymetry" @861
shadertoyChannel2="none" @862
shadertoyChannel3="none" @863
shadertoyMaskLow=0.0f @865
shadertoyMaskHigh=1.0f @866
shadertoyEvery=1U @867
shadertoyElevMin=-10.0f @872
shadertoyElevMax=15.0f @873
shadertoyWaterMaxDepth=1.0f @874
shadertoyWaterFlowScale=1.0f @875
demDistScale=1.0f @876
fistBumpEnabled=true @877
handHalos=true @878
heartsEnabled=true @879
heartsMinFists=4 @880
heartsFistConfidence=0.55 @881
heartsGroupRadius=14.0 @882
heartsCenterRadius=25.0 @883
heartsHoldSec=0.4 @884
heartsCooldownSec=15.0 @885
heartsDurationSec=12.0 @886
heartsOpacity=0.9f @887
fistMaxFingers=1 @888
fistHandMatchDist=8.0 @889
fistMinConfidence=0.5 @890
fistMinClosingSpeed=25.0 @891
fistContactDistFactor=1.1 @892
fistCooldown=1.0 @893
fistCooldownRadius=10.0 @894
fistMaxStrengthSpeed=120.0 @895
handMaxFgDepth=0U @896
handMinBlobSize=700U @897
handMaxBlobSize=20000U @898
handMaxDepthDist=4U @899
handFistRoundness=0.7f @900
handFistMinArea=700U @901
handFistMaxArea=20000U @902
waveSpeed=30.0 @903
waveMaxRadius=50.0 @904
waveRingWidth=3.0f @905
waveLifetime=2.0 @906
waveBaseAmplitude=1.0 @907
waveMaxActive=8 @908
waveColor=waveColor @913
crustEnabled=true @915
crustBandCenter=0.0 @917
crustBandWidth=12.0 @918
crustBloomTime=4.0 @919
crustDisturbThreshold=0.3 @920
crustSlimeSuppress=1.5 @921
rdEnabled=true @923
rdDisturbThreshold=2.0 @924
rdTerrainAdapt=true @925
rdWipeRadius=24.0 @926
rdStepsPerFrame=10 @927
rdElevMin=-5.0 @931
rdElevMax=20.0 @932
physarumEnabled=true @934
physarumAgents=80000 @935
physarumElevMin=-1.0 @936
physarumElevMax=20.0 @937
physarumWetDepthThreshold=2.0 @938
physarumNodeDepthThreshold=3.0 @939
physarumNodeWaterAmplify=2.0 @940
physarumMaxNodes=16 @941
physarumDecay=0.5 @942
physarumDiffuse=0.6 @943
physarumSlopeCost=4.0 @944
physarumAgeGrowRate=0.5 @945
physarumAgeDecayRate=0.25 @946
physarumWaterReadbackInterval=0.25 @947
physarumCrustSuppress=1.0 @948
crustSuppress=physarumCrustSuppress @949
eggsEnabled=false @952
eggScanInterval=0.75 @953
eggCraterRimRadius=6 @955
eggCraterMinDepth=1.5 @956
eggCraterMinRelief=2.0 @957
eggDeepDigThreshold=-8.0 @958
eggFlatHold=8.0 @959
eggPeakBorderMargin=12 @960
rdAutoSeed=true @965
rdAutoSeedCount=5 @966
rdAutoSeedIntervalSec=12.0 @967
abyssGame=false @969
abyssSeaLevel=0.0 @970
abyssWhaleDraft=2.0 @971
abyssBorderCells=6 @974
abyssNumWhales=1 @975
abyssNumKrakens=1 @976
abyssCreatureSize=16.0f @977
squidDepthThreshold=-12.0 @978
cellsPerSquid=24 @979
maxSquids=5 @980
squidAreaPerSquidCm2=3.0 @981
huntIntervalMin=120.0 @982
huntIntervalMax=180.0 @983
squidRespawnMin=120.0 @984
squidRespawnMax=180.0 @985
huntEscapeChance=0.0 @986
worldNextCommand="bin/next-world.sh" @988
worldPrevCommand="bin/previous-world.sh" @989
worldAutoCycle=true @991
worldCycleIntervalSec=300.0 @992
worldColorCycleMaxSpeed=30.0f @993
worldColorCycleDecaySec=30.0f @994
sandBrushRadius=6.0 @996
sandBrushRate=10.0 @997
controlPipeName="" @998
waveWaterStrength=0.1f)*sf @1632
waterTableSize=(array, 2 ints) @837
```

### 2.4 Keyboard / event-tool bindings

Registration order is the binding contract: `Application::addEventTool(name,0,eventId)` at `Sandbox.cpp:1751-1767`; Vrui names the tool class `VruiApplicationEventToolClass<eventId>`, and `etc/vrui-app-SARndbox.cfg` binds to that number, so reordering silently rebinds keys (KB §7).

| eventId | tool name (`Sandbox.cpp`) | handler (`eventCallback` `:5131-5243`) | key in `etc/vrui-app-SARndbox.cfg` |
|---:|---|---|---|
| 0 | Pause Topography `:1751` | toggles `pauseUpdates` | **unbound** (no section) |
| 1 | Set Roughness `:1752` | `requestRoughnessGrid(slider)` | `t` (cfg:155) |
| 2 | Set Absorption `:1753` | `requestAbsorptionGrid(slider)` | `y` (cfg:160) |
| 3 | Previous World `:1759` | `runPreviousWorldCommand` → `system("<worldPrevCommand> &")` | `3` |
| 4 | Next World `:1760` | `runNextWorldCommand` | `4` |
| 5 | Color Cycle Slower `:1761` | `kbCycleSpeed/=1.5`, off below 2 | `5` |
| 6 | Color Cycle Faster `:1762` | ×1.5 up to 60 | `6` |
| 7 | Wave Burst `:1763` | centre shockwave + `rdWipeAtWorld` | `w` |
| 8 | Spawn Whale `:1764` | `abyssGame->spawnWhale()` | `u` |
| 9 | Spawn Kraken `:1765` | `spawnKraken()` | `i` |
| 10 | Abyss Reset `:1766` | `abyssGame->reset()` | `b` |
| 11 | Seed Reaction `:1767` | `reactionField->seedRandom(4)` | `v` |

Other bindings in `etc/vrui-app-SARndbox.cfg` (171 lines; `uiFontTextHeight 0.6`, a `Window` 1600×1200 at (0,0) undecorated, a `Screen` 24×18, `mouseIdleTimeout 5`):
mouse buttons 1/2 → `GlobalWaterTool` (rain/dry; fixed rates `globalWaterAddRate`/`globalWaterDrainRate`); `r`/`f` → `LocalWaterTool` (rain/dry at pointer); `e`/`x` → `SandSculptTool` (raise/excavate);
`7 8 9 0` → Vrui `ScriptExecutorTool` running `toy-next.sh`, `toy-off.sh`, `ecosystem-cycle.sh`, `reaction-cycle.sh`; `g h j k l` → `ScriptExecutorTool` running `toy-contourflow.sh`, `toy-galaxybasin.sh`, `toy-auroracrown.sh`, `toy-voidportal.sh`, `toy-emberstorm.sh`.
All nine `ScriptExecutorTool` paths are absolute `/home/robert/src/arsandbox-shadertoy/bin/*.sh`. The repo file is a copy of what must be installed as Vrui's per-app config (`~/.config/Vrui-14.1/Applications/SARndbox.cfg`, KB §7); how it is installed is **not established from the repo**.
Tool classes also contribute mouse-driven behaviour: `GlobalWaterTool` "Manage Water" (`GlobalWaterTool.cpp:43`), `LocalWaterTool` "Manage Water Locally" (`LocalWaterTool.cpp:48`), `SandSculptTool` "Sculpt Sand" (`SandSculptTool.cpp:43`); `LocalWaterTool` also draws a transparent marker (`Vrui::TransparentObject`).
Mouse sculpt: `Sandbox::sculpt` `:2008`, `applyBrush` `:1968`.

### 2.5 Scripts in `bin/` and `tools/`

| file | lines | what it does | platform dependency |
|---|---:|---|---|
| `bin/world-lib.sh` | 49 | `send` (timeout-1 write to `bin/pipe.fifo`, 0.12 s sleep), `world_reset` (`worldReset`,`toyBlend warp`), `water_profile`, `reaction_profile` | bash, `timeout` |
| `bin/*.sh` world scripts (18: abyss, alien-toxic-world, alist-1-mercury-default, arctic-crystal-world, bioluminescence, coral-lagoon, default-world, electric-storm, emerald-circuit, hydrothermal-vents, inverted-neon-world, kelp-forest, lava-world, neon, twilight-zone, vanilla-default, vanilla-world, volcanic-inferno) | 19-35 each | each = sequence of pipe commands: `colorMap`, `worldLabel`, water profile, overlays, contours | bash |
| `bin/next-world.sh` / `previous-world.sh` | 53 / 56 | read `etc/worlds.list`, keep an index in `/tmp/arsandbox-<dir>-current-world`, `exec` the world script | `/tmp` |
| `bin/curate-worlds.sh` | 394 | `list active use set add remove reset` for `etc/worlds.list` from `etc/worlds.catalog` + `etc/playlists` | bash |
| `bin/toy-next.sh` `toy-off.sh` `toy-select.sh`, plus 5 `toy-<name>.sh` | 36 / 13 / 27 / 3 each | toy cycle state in `/tmp/arsandbox-*-current-toy`; read the toy list from `arcade-map.json` via `python3 -c` | bash, python3, `/tmp` |
| `bin/ecosystem-cycle.sh` / `reaction-cycle.sh` | 34 / 26 | 4-state cycles (`off→predation→aggressive→mutualism`; `on→invert→random→off`), state in `/tmp/arsandbox-*` | bash, `/tmp` |
| `bin/launch-exhibit.sh` | 63 | single-instance guard via `lsof bin/pipe.fifo`; starts `arcade-buttons.py`; starts SARndbox `-uhm -cp bin/pipe.fifo`; waits for the pipe; runs `coral-lagoon.sh`; `DISPLAY=:0`, `XAUTHORITY` from `.mutter-Xwaylandauth.*`; `zenity` dialogs | Linux/X11 |
| `bin/sarnd` | 52 | one-shot "send a command" helper, probes 3 hard-coded checkouts, `fuser`, `timeout 2` | Linux, absolute `$HOME/src` paths |
| `bin/arcade-buttons.py` | 1,085 | arcade daemon (2.6) | Linux joydev, `termios`, FIFO |
| `bin/capture-buttons.py` | 134 | prints joydev button numbers | Linux joydev |
| `bin/arcade-map.json` | 87 | button/key map, params, steering (2.6) | |
| `tools/run-synth.sh` | 220 | builds then runs the synthetic stream: scene select `SYNTH_SCENE` (islands default, ramp, abyss, islandmorph, crater, twinpeaks, flat, deeppit), keep-alive FIFOs, X11 window placement with `xrandr`/`xwininfo` + inline Xlib-via-ctypes (`ctypes.cdll.LoadLibrary("libX11.so.6")`), NVIDIA PRIME env | Linux/X11 only |
| `tools/desktop-synth-demo.sh` | 52 | 10-minute looping festival demo around run-synth | bash |
| `tools/synth-kinect.cpp` | 603 | stream generator (3.8) | needs the Kinect package |
| `tools/verify-synth.cpp` | 44 | depth-stream checker | Kinect package |
| `tools/make-palettes.py` | 662 | regenerates `etc/*.cpt` (stdlib only: `colorsys`, `os`) | portable |
| `tools/validate-worlds.py` | 390 | checks world scripts without executing them (stdlib) | portable |
| `tools/sprites/make_atlas.py` / `render_creatures.py` | 567 / 104 | atlas packer (needs Pillow) / Blender headless renderer (`bpy`) | portable given Blender |
| `tests/run_tests.sh` | – | g++17 + ASan/UBSan unit tests of the 5 pure-logic units | GCC flags |

### 2.6 The arcade daemon contract

- **Input:** Linux joydev `/dev/input/js0` (`JS_DEVICE`, `arcade-buttons.py:190`), 8-byte events `struct "<IhBB"` (time ms, value, type 0x01 button / 0x02 axis / 0x80 init; `:47-52`); `--keyboard` reads single keys from `/dev/tty` with `termios`/`tty` (`:606`); `--selftest` runs with a mock sender and no hardware.
- **Config:** `bin/arcade-map.json` (overrides built-in defaults `:125-189`): `buttons` {2 prev_world, 3 next_world, 4 toy_off, 5 toy_next, 6 drain_water, 7 add_water, 8 ecosystem_cycle, 9 reaction_cycle, 10 cycle_slower, 11 cycle_faster}; `keys` map; `params` (`water_step 0.25`, `drain_step 2.0`, `cycle_min/max/step 2/30/4`, `toy_list` of 7 toys, `toy_opacity 1.0`, `ecosystem_presets` 4 entries); `steer` (`x_axis 1`, `y_axis 0`, `deadzone 0.22`, `invert_x/y true`, `send_interval 0.12`). The built-in defaults use buttons 0-10, i.e. the JSON and the KB §5a disagree; the physical numbering was never captured on hardware per KB §12.6.
- **Output:** writes text lines to `<bin dir>/pipe.fifo` with `os.open(O_WRONLY|O_NONBLOCK)` (`:83`; `ENXIO` = no reader, logged, not fatal) and **runs scripts** with `subprocess.Popen([path])` (`:103`): `next-world.sh`, `previous-world.sh`, `toy-next.sh`, `toy-off.sh`, `ecosystem-cycle.sh`, `reaction-cycle.sh` (`:319-345`).
- **Semantics:** water buttons are spring-loaded: press sends `addWater +step`, release sends the opposite sign; reconnect auto-cancels a held faucet; joystick steering sends `whaleControl dx dy` every 0.12 s outside the dead-zone; the daemon retries the device every 2 s. Pipe commands used: `addWater`, `addWaterGentle`, `waveBurst`, `colorCycle`, `toyOpacity`, `physarumPreset`, `crustDisturb`-equivalent, `whaleControl`, `physarumSense/rdGraze/rdTrailFeed` (via the ecosystem presets).
- Daemon lifecycle: started by `bin/launch-exhibit.sh:39-41` (`pgrep -f "python3 .*arcade-buttons\.py"` idempotence).

### 2.7 Other runtime surfaces

- **Hot reload:** `IO::FileMonitor` watches 7 of the 8 composed fragment files (7 `SurfaceAdd*` + `SurfaceIlluminate.fs`) (`SurfaceRenderer.cpp:810-816`: ContourLines, Illuminate, WaterColor, Shadertoy, Crust, Abyss, Reaction; **not** Physarum) and bumps `surfaceSettingsVersion` (`:131-135`) to relink the composed shader; polled each render at `:1094`. `toyReload`/`toyLoad` reload toy files on demand (`ShadertoyAdapter.cpp:438-474`). KB §7 documents that rename-style editor writes defeat the inotify watch (Linux inotify behaviour inside Vrui's `IO::FileMonitor`; implementation not in the repo).
- **Compiled-in paths:** `Config.h` is generated by `make config` from `Config.h.template` (`makefile:124-130`): `CONFIG_CONFIGDIR` = `$(ETCINSTALLDIR)`, `CONFIG_SHADERDIR` = `$(SHADERINSTALLDIR)`; defaults `SARndbox.cfg`, `BoxLayout.txt`, `ProjectorMatrix.dat`, `HeightColorMap.cpt` (`Config.h.template:28-31`). Every relative file name (`-slf`, `-fpv`, `-uhm`, `colorMap`) is resolved against `CONFIG_CONFIGDIR`; absolute names are used as is (`Sandbox.cpp:181-196`, `ElevationColorMap.cpp:92-100`).
- **Window output:** projector window geometry, fullscreen and decoration come from Vrui's config (`vrui-app-SARndbox.cfg` `Window` section); the app only picks per-window RenderSettings by window index (`Sandbox.cpp:4811-4817`).
- **Logging:** all diagnostics to stdout/stderr (`std::cerr` ×many, `Misc::formatted*`); `BENCH` lines to stderr.

---

## 3. File formats on disk and on the wire

Paths are relative to the repo root unless absolute. "Reader" / "writer" give `file:line`.

### 3.1 `BoxLayout.txt` (sandbox geometry in camera space)

Text. Line 1: base plane `(nx, ny, nz), offset`; then 4 lines `(x, y, z)` = the four sandbox corners (order: lower-left, lower-right, upper-left, upper-right, per the synth writer `tools/synth-kinect.cpp:589-598`).
Reader: `IO::openFile` + `IO::ValueSource` + `Misc::ValueCoder<Geometry::Plane/Point>` at `Sandbox.cpp:1268-1285`. Path: `-slf` or cfg `sandboxLayoutFileName`, default name `BoxLayout.txt` from `Config.h.template:29`, resolved under `CONFIG_CONFIGDIR` unless absolute.
Writer for real rigs: not in this repo (the KB treats the file as produced by the Kinect package's calibration tool; not verified here). The synth tool writes its own at `tools/synth-kinect.cpp:577-600`.

### 3.2 `ProjectorMatrix.dat` (camera-to-projector 4×4 homography)

Binary: 16 little-endian IEEE float64, row-major, 128 bytes. Reader `Sandbox.cpp:181-210` (`Misc::LittleEndian`, file opened with `setEndianness(Misc::LittleEndian)` at `:196-211`); writer `CalibrateProjector.cpp:796-797`. Used when `-fpv` is given or cfg; **not** used in the shipped launch (`bin/launch-exhibit.sh:46` has no `-fpv`).

### 3.3 `.cpt` colour maps (`etc/*.cpt`, 20 files)

Reader `ElevationColorMap.cpp:60-160`. Two syntaxes picked by extension (`Misc::hasCaseExtension(name,".cpt")`):
`.cpt`: lines `key R G B`, R/G/B 0-255, whitespace separated (GMT style). Other extension: `key, r, g, b`, floats 0..1, comma punctuation.
Result: key list + colour list → `setColors(n,colors,keys,256)` builds a **256-entry RGB8 1-D texture** (`ElevationColorMap.cpp:218`), applied to elevation in `SurfaceRenderer` as a height-to-colour lookup (`SurfaceRenderer.cpp` uniform `heightColorMapTexture`).
Generator: `tools/make-palettes.py` (stdlib only). Relative names resolve under `CONFIG_CONFIGDIR` (`ElevationColorMap.cpp:92-100`); the pipe command `colorMap` and `-uhm [file]` use the same loader.

### 3.4 World catalogue, lists, playlists (shell-level only)

None of these is read by C++ (`grep -n 'worlds\.\(catalog\|list\)' *.cpp *.h` returns nothing). Readers are the shell scripts and one Python checker:
- `etc/worlds.catalog`: 15 rows `id|script|theme|label`.
- `etc/worlds.list`: 10 active entries, script paths relative to repo root; read by `bin/next-world.sh` / `previous-world.sh`.
- `etc/playlists/{all,nautical,fantasy}.playlist`: 13 / 6 / 5 world ids, `#` comments (`etc/playlists/all.playlist:1-4`).
- `bin/curate-worlds.sh` (394 lines) edits `worlds.list` from catalog + playlists; `tools/validate-worlds.py` (390 lines) checks them without running scripts.
- `etc/alist.txt` (the "A-list" showpiece table): one entry per line, `<n>  <title>  bin/alist-<n>-….sh …`; the world script is mentioned in `bin/README-arcade.md:201`. No C++ file reads it and `grep -rn alist tools/*.py bin/*.sh bin/*.py` finds only the world script's own comment, so it is documentation.

### 3.5 Abyss sprite atlas

`etc/abyss-sprites/atlas.png` (2048×2048 RGBA) is loaded with `Images::readGenericImageFile` (`AbyssSpriteAtlas.cpp:95`), path built at `Sandbox.cpp:1604-1607` from `CONFIG_CONFIGDIR`.
`etc/abyss-sprites/atlas.json` (`atlasSize 2048`; clips → `fps`, `frames[u0,v0,u1,v1]`) is **not parsed by C++**: `tools/sprites/make_atlas.py` (Pillow) emits the JSON, `AbyssSpriteDefs.h/.cpp` (compiled-in UV tables) and the PNG together (`make_atlas.py:80-82`). A rewrite that wants data-driven sprites must add a JSON reader; the data already exists.
Creature sources: `tools/sprites/render_creatures.py` (Blender `bpy`, headless).

### 3.6 Kinect calibration / intrinsics (not in the repo)

Camera selection `Sandbox.cpp:1198-1241`: `-f` → `Kinect::FileFrameSource`; `-p` → `MultiplexedFrameSource::create(Comm::openTCPPipe(...))`; else `Kinect::openDirectFrameSource(cameraIndex,false)` then `configure(Camera section)`. Intrinsics come from `camera->getIntrinsicParameters()` (`:1266`) and depth correction from the same object.
Installed package data (read with `ls -l`, not modified): `/usr/local/etc/Vrui-14.1/Kinect-5.1/IntrinsicParameters-A00366A18104044A.dat` (256 bytes = 32 doubles) and `KinectServer.cfg`. The reader for that per-serial file is inside `libKinect.so` (not in this repo); its path format string was not found by a `strings` search.
**Gap:** the rig's camera serial per the KB is `V2-070654640947` and **no intrinsics file exists for it** under that directory. Where Kinect v2 intrinsics come from at run time is therefore **not established**. The rewrite needs its own depth-camera API (libfreenect2 or similar) anyway; the contract it must satisfy is `Kinect::FrameBuffer` 512×424 of 16-bit raw depth plus `IntrinsicParameters` (`FrameSource.h:137-150` in `/usr/local/include/Vrui-14.1/Kinect/`).

### 3.7 `.color` / `.depth` replay streams (synthetic and recorded)

Writer `tools/synth-kinect.cpp:449-491` (built on the Kinect package's `FrameSaver` writers; `tools/README-synth.md:4`). Little-endian.
`<prefix>.color`: UInt32 version 2, lens distortion, `PTransform`, raw (non-Theora) colour stream header (width, height, 0), then per frame a Float64 timestamp.
`<prefix>.depth`: UInt32 version 6, 3×SInt32 dummy depth-correction, UInt8 0 (lossless), lens distortion, `PTransform`, `ExtrinsicParameters`, then `DepthFrameWriter` frames.
Content: 512×424 depth in **tenths of mm**, invalid pixel = 2047, 30 fps, plus `<prefix>-boxlayout.txt`. Reader = Vrui Kinect `FileFrameSource`; the repo has `tools/verify-synth.cpp` (44 lines) as checker.
Gap: the exact field widths of the lens-distortion/`PTransform` blocks are defined by the Kinect library, not this repo.

### 3.8 RemoteServer / RemoteClient wire format (TCP, default port 26000)

`RemoteServer.cpp:110-175`, mirrored by `RemoteClient.cpp`. Little-endian host order with an endianness handshake.
1. Server → client: UInt32 `0x12345678`; per axis (2) UInt32 `gridSize` and Float32 `cellSize`; 2×Float32 `elevationRange`.
2. Client → server: UInt32 endianness token (`0x78563412` ⇒ client wants byte-swapped data).
3. Then UInt16 message tokens. Token 0 = client position update: 3×Float32 position + 3×Float32 direction.
4. Server frames: first frame intra-coded (`IntraFrameCompressor`, constructed per client at `RemoteServer.cpp:239`; one frame carries 3 grids, their identity not traced), later frames inter-coded (`InterFrameCompressor`).
Grids are quantised to 16 bits before coding (`quantizeGrid`, `RemoteServer.cpp:56`, `eScale=65535/(range)`, `:314-315`).
Compressors: Huffman with a built-in codebook (`HuffmanBuilder.cpp`, codebook `IntraFrameCompressor.cpp:33`), prediction by Paeth filter (`predictPaeth` `IntraFrameCompressor.cpp:116`, serpentine row order `:190-215`), `codeMax=256`, zero-run cap 512; inter frame codes the difference to the previous frame. `BitSink/BitSource` do the bit packing through `IO::File`.
Pure logic, no Vrui types in the codecs except `IO::File`; encode/decode round-trip tests are **not** present in `tests/` (`ls tests/`): gap.
Client dependency set: `SarndboxClient` uses `Threads::EventDispatcherThread`, 5 inline GLSL programs, `GLSphereRenderer` etc. (`SandboxClient.cpp`).

### 3.9 Other files written by the app

- Roughness/absorption grids: GLMotif menu "Save/Load Grid Properties…" → TIFF via libtiff: 2 samples/pixel, 32-bit IEEE float, uncompressed, contiguous (`PropertyGridCreator.cpp:395-404`). The loader reads it back with `Images::readGenericImageFile`-style path (`:253-260`).
- Logs: only stdout/stderr; scripts redirect to `/tmp/arcade-daemon.log`, `/tmp/sarndbox-app.log` (`bin/launch-exhibit.sh:41,46`).
- Script state: `/tmp/arsandbox-<dir>-current-world`, `…-current-toy`, ecosystem and reaction cycle indexes (see 2.5).

---

## 4. GPU usage

Context: **legacy OpenGL compatibility profile**. No `#version` line in any shader (`grep -L '^#version' share/Shaders/*.fs share/Shaders/*.vs | wc -l` → 35), so each compiles as GLSL 1.10 default; 26 files carry `#extension GL_ARB_texture_rectangle : enable` and 3 carry `GL_ARB_draw_buffers` (`grep -l '#extension' share/Shaders/*.[fv]s | wc -l`).
Fixed-function matrix stack, lighting, `glBegin/glVertex` immediate mode, `gl_FragColor/gl_FragData`, `texture2DRect`, `GLhandleARB` shader API, EXT framebuffer objects, ARB VBOs.

### 4.1 Shader inventory (35 files; table generated by script from the files)

Columns: `lines`; loader; features found by `grep` (ext = `#extension`, t2DRect = `texture2DRect`, s2DRect = `sampler2DRect`, MRT = `gl_FragData`, FragColor = `gl_FragColor`, MVP = `gl_ModelViewProjectionMatrix`); count of `uniform` declarations.

| file | lines | loader (file:line) | legacy GLSL features present | uniforms |
|---|---:|---|---|---:|
| `CrustFieldShader.vs` | 16 | CrustField.cpp:139-140 | t2DRect, gl_Vertex, FragCoord, Position | 0 |
| `CrustUpdateShader.fs` | 88 | CrustField.cpp:139-140 | ext, t2DRect, s2DRect, FragColor, FragCoord | 11 |
| `PropertyGridCreatorShaderRGB.fs` | 51 | PropertyGridCreator.cpp:182 | ext, t2DRect, s2DRect, MRT, FragCoord, discard | 4 |
| `PropertyGridCreatorShaderYpCbCr.fs` | 51 | PropertyGridCreator.cpp:182 | ext, t2DRect, s2DRect, MRT, FragCoord, discard | 4 |
| `ReactionFieldShader.vs` | 16 | ReactionField.cpp:205-206 | t2DRect, gl_Vertex, FragCoord, Position | 0 |
| `ReactionUpdateShader.fs` | 228 | ReactionField.cpp:205-206 | ext, t2DRect, s2DRect, FragColor, FragCoord | 15 |
| `ShadertoyChannelBridge.fs` | 65 | ShadertoyAdapter.cpp:408-474 | ext, t2DRect, s2DRect, FragColor, FragCoord | 6 |
| `ShadertoyFullscreen.vs` | 18 | ShadertoyAdapter.cpp:408-474 | gl_Vertex, Position | 0 |
| `SurfaceAddAbyss.fs` | 816 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, t2D, varying | 18 |
| `SurfaceAddContourLines.fs` | 100 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, s2DRect | 2 |
| `SurfaceAddCrust.fs` | 124 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, s2DRect, varying | 2 |
| `SurfaceAddPhysarum.fs` | 74 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, s2DRect, varying | 3 |
| `SurfaceAddReaction.fs` | 91 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, s2DRect, varying | 4 |
| `SurfaceAddShadertoy.fs` | 112 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2D, varying | 6 |
| `SurfaceAddWaterColor.fs` | 330 | SurfaceRenderer.cpp:385-486 (+inline assembly :150-502) | ext, t2DRect, s2DRect, varying | 8 |
| `SurfaceDepthShader.fs` | 25 | DepthImageRenderer.cpp:173-181 | none | 0 |
| `SurfaceDepthShader.vs` | 35 | DepthImageRenderer.cpp:173-181 | ext, t2DRect, s2DRect, gl_Vertex, Position | 2 |
| `SurfaceElevationShader.fs` | 29 | DepthImageRenderer.cpp:173-181 | FragColor, varying | 0 |
| `SurfaceElevationShader.vs` | 43 | DepthImageRenderer.cpp:173-181 | ext, t2DRect, s2DRect, gl_Vertex, Position, varying | 4 |
| `SurfaceIlluminate.fs` | 29 | SurfaceRenderer.cpp:385-486 | varying | 0 |
| `Water2BathymetryUpdateShader.fs` | 46 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 3 |
| `Water2BoundaryShader.fs` | 37 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 1 |
| `Water2EngineeringEulerStepShader.fs` | 36 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 3 |
| `Water2EngineeringRungeKuttaStepShader.fs` | 38 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 4 |
| `Water2EngineeringSlopeAndFluxAndDerivativeShader.fs` | 200 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, MRT, FragCoord | 8 |
| `Water2EulerStepShader.fs` | 37 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 4 |
| `Water2MaxStepSizeShader.fs` | 45 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, MRT, FragCoord | 2 |
| `Water2RungeKuttaStepShader.fs` | 40 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 5 |
| `Water2SlopeAndFluxAndDerivativeShader.fs` | 187 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, MRT, FragCoord | 7 |
| `Water2WaterAdaptShader.fs` | 41 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, FragColor, FragCoord | 2 |
| `Water2WaterAddShader.fs` | 28 | WaterTable2.cpp:640-737 | FragColor, varying | 0 |
| `Water2WaterAddShader.vs` | 36 | WaterTable2.cpp:640-737 | gl_Vertex, Position, varying, attribute | 2 |
| `Water2WaterUpdateShader.fs` | 95 | WaterTable2.cpp:640-737 | ext, t2DRect, s2DRect, MRT, FragCoord | 6 |
| `WaterRenderingShader.fs` | 31 | WaterRenderer.cpp:132-133 | FragColor, discard, varying | 0 |
| `WaterRenderingShader.vs` | 110 | WaterRenderer.cpp:132-133 | ext, t2DRect, s2DRect, gl_Vertex, lights, material, Position, varying | 5 |

13 Shadertoy toys under `share/Shaders/Shadertoys/` (`AuroraCrown ContourFlow EmberStorm FlowNoise GalaxyBasin Hearts MercuryFlow OrbitTrap Popcorn StormLattice VoidPortal WarpMarble` + `Template`) are user GLSL wrapped at run time by `ShadertoyAdapter.cpp:469` and compiled as `GL_TEXTURE_2D` programs (`sampler2D`), not rectangle textures. The adapter feeds a Shadertoy-style `iResolution/iTime/iMouse/iChannel0-3` contract (`ShadertoyAdapter.cpp:408-474`, `ShadertoyChannelBridge.fs`).
Inline GLSL (not in `share/Shaders`): `SurfaceRenderer.cpp:150-502` (the surface program is **assembled at run time from string fragments plus the 7 `SurfaceAdd*` files and `SurfaceIlluminate.fs`**, relinked whenever one of 7 of them changes on disk), `SandboxClient.cpp` (5 programs), `PropertyGridCreator.cpp:174-175` (pass-through vertex), `ShadertoyAdapter.cpp:469`.
Loader helpers: `compileVertexShader/compileFragmentShader` `ShaderHelper.cpp:32-60` read from `CONFIG_SHADERDIR`; `Shader` class (`Shader.cpp`) wraps program + uniform locations; ordered-uniform storage auto-sizes (`setNumUniforms(uniformCount)` `Shader.cpp:104`). `SurfaceRenderer.cpp` has 56 `setUniformLocation` and 53 `uploadUniform` calls: grep `-c`.

### 4.2 Render targets and formats

| owner | texture(s) | format / target | FBO |
|---|---|---|---|
| WaterTable2 | bathymetry ×2 slots | R32F, `GL_TEXTURE_RECTANGLE_ARB` (`WaterTable2.cpp:536-549`) | bathymetry FBO (draw buffer NONE, depth-only trick) |
| | quantity ×3 slots (water depth, momentum x,y) | RGB32F rectangle | integration FBO (attach 0-2; snow 3-4) |
| | snow ×2 slots | R32F | same integration FBO |
| | derivative | RGB32F | derivative FBO, MRT `glDrawBuffersARB(2)` |
| | maxStepSize ×2 | R32F | maxStepSize FBO |
| | water (render-water mask) | R32F | water FBO, additive blend |
| CrustField | ping-pong | RGBA32F rectangle | 1 FBO, 1 pass / step |
| ReactionField | ping-pong | RGBA32F rectangle | 1 FBO; `glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT+(1-current))` per step (`ReactionField.cpp:476-484`) |
| PhysarumField | trail | RGBA32F rectangle, **CPU-simulated** (`PhysarumSim`), uploaded every frame | none |
| ShadertoyAdapter | ping-pong + channel bridge | RGBA8 `GL_TEXTURE_2D` | FBO |
| PropertyGridCreator | colour image (RGBA8 rectangle) + grid | RG32F rectangle (`PropertyGridCreator.cpp:143,152`) | grid FBO |
| SurfaceRenderer | contour-line pass | R32F rectangle + depth renderbuffer | FBO |
| DepthImageRenderer | depth image | R32F rectangle texture + VBO mesh (`SurfaceDepth`/`SurfaceElevation` shaders) | none |
| AbyssSpriteAtlas | atlas | RGBA8 2048×2048 | none |
| ElevationColorMap | height colour map | RGB8 1-D 256 | none |

Required GL features by header (`grep -hoE 'GL/Extensions/GL[A-Za-z_]+' *.cpp *.h | sort -u`): `GLARBShaderObjects`, `GLARBVertexShader`, `GLARBFragmentShader`, `GLARBTextureRectangle`, `GLARBTextureFloat`, `GLEXTFramebufferObject`, `GLARBTextureRg`, `GLARBDrawBuffers`, `GLARBVertexProgram`, `GLARBVertexBufferObject`, `GLARBShadow`, `GLARBMultitexture`, `GLARBDepthTexture`, `GLARBDepthClamp`. Float textures in use: `RGBA32F`, `RGB32F`, `R32F`, `GL_LUMINANCE32F_ARB`.

### 4.3 Water-step pass order (per sub-step, `WaterTable2.cpp:1037`)

(1) slope/flux/derivative (MRT, 2 targets) → (2) max-step-size reduction (≈log2(640) ping-pong passes down to 1×1, then `glReadPixels(0,0,1,1,GL_LUMINANCE,GL_FLOAT)` at `:394`; skipped on amortised sub-steps) → (3) Euler step → (4) derivative again → (5) Runge-Kutta step → (6) boundary shader if `dryBoundary` (`:1120`) → (7) water-add (additive render functions, `:1163`) → (8) water update (`:1188`).
Bathymetry update runs once per new depth frame (`:918/:966`), water-adapt at `:1013`.
Total per frame at the benchmarked average of 6.8 sub-steps ≈ 6.8 × 6–7 passes + reductions; exact pass count per sub-step is data-dependent (log2 reduction).

### 4.4 GPU readbacks (CPU↔GPU sync points)

| call | where | why |
|---|---|---|
| `glReadPixels` 1×1 | `WaterTable2.cpp:394` | max stable step size (CFL) |
| `glGetTexImage` | `WaterTable2.cpp:1264` (`readBathymetryTexture`), `:1277` (`readSnowTexture`), `:1290` (`readQuantityTexture`) | bathymetry, snow and water-level grids for `GridRequest` consumers (calls `Sandbox.cpp:4832, 4889, 4896, 4938-4940, 4975`) |
| `glGetTexImage` | `Sandbox.cpp:4914` | crust field to CPU |
| `glGetTexImage` | `ReactionField.cpp:553` | RD snapshot (every `rdSnapshotEvery` frames) |
| `glGetTexImage` | `PropertyGridCreator.cpp:392` | roughness/absorption grid to TIFF |

Water/snow readbacks are completed through `GridRequest` (`Sandbox.h:150`, mutex-guarded) in `display()` (`Sandbox.cpp:4885-4900, 4933, 4968`) and consumed by the next `frame()`: logic that needs water depth (Physarum basin nodes, egg watcher, abyss) lags by one frame.
Upload per frame: depth image (`setDepthImage` `Sandbox.cpp:2493`), Physarum trail (`:4925`).

### 4.5 What the GL code does not use

No `#version`, no uniform buffers, no compute shaders, no instancing, no geometry/tessellation shaders, no GL debug output, no timer queries (`grep -nE 'glGenQueries|GL_TIMESTAMP|glDispatchCompute' *.cpp` → nothing; checked). A rewrite can target any GL 3.3 core or D3D11-class API without losing a feature, **except** the dependence on rectangle textures and `gl_FragCoord` pixel addressing in every field shader (to be re-expressed with normalised or `texelFetch`).

---

## 5. Threads and timing

No `std::thread`, `pthread` or `std::mutex` anywhere in the repo (`grep -nE 'std::thread|pthread|std::mutex' *.cpp *.h *.icpp` → nothing). All concurrency is Vrui's `Threads::` wrappers.

### 5.1 Threads and hand-over

| thread | created / source | what it does | hand-over to main thread |
|---|---|---|---|
| Vrui main loop | Vrui (`VRUI_APPLICATION_RUN` `Sandbox.cpp:5252`) | calls `frame()` then `display()` for each window | n/a |
| Kinect camera thread(s) | library (`camera->startStreaming(...)` `Sandbox.cpp:1676/1678`) | USB/driver decode, calls `rawDepthFrameDispatcher` | callback `Sandbox.cpp:238` |
| FrameFilter thread | `Threads::Thread` `FrameFilter.cpp:271` | wait on `MutexCond` (`inputCond.wait` `:46`), temporal/spatial filter | `outputFrames` `TripleBuffer` `FrameFilter.h:54-72`, then `outputFrameFunction` → `Sandbox::receiveFilteredFrame` (`:247`) posts to `filteredFrames` `TripleBuffer` and calls `Vrui::requestUpdate()` (`:253`) |
| HandExtractor thread | `HandExtractor.cpp:309` | wait on `MutexCond`, blob/finger finding | `extractedHands` TripleBuffer (`HandExtractor.cpp:236-265`), read with `lockNewExtractedHands` (`Sandbox.cpp:2499`) |
| RemoteServer comm thread | `communicationThread` `RemoteServer.cpp:332` (only with `-remote`) | `Threads::EventDispatcher` loop over listening/client sockets | `clientPositions` and `grids` TripleBuffers (`RemoteServer.h:105-113`) |
| SandboxClient network | `Threads::EventDispatcherThread` | receive and decode frames | its own triple buffer (client only) |
| CalibrateProjector | disk-extractor callbacks | `diskList` TripleBuffer | calibrate tool only |

Locks: `Threads::Mutex` guards `GridRequest` (`Sandbox.h:150`, `:225`). `Vrui::requestUpdate()` is the only cross-thread wake-up of the main loop; `Vrui::scheduleUpdate(now+1/30)` at `Sandbox.cpp:4786` and `:4800` keeps `frame()` running when no camera frames arrive (needed for the pipe and the synthetic overlays).
`TripleBuffer` = single producer, single consumer, latest-value-wins, no queue: dropped frames are by design.
Library threads whose number and priority are **not established from the repo**: Vrui's own, Kinect driver's.

### 5.2 `frame()` order (`Sandbox.cpp:2421-4801`)

1. `remoteServer->frame` (`:2423`); hearts restore; world auto-cycle timer (`:2429`; `worldAutoCycle` default true / 300 s → `system()` of the next-world script).
2. `filteredFrames.lockNewValue()` (`:2439`); sculpt offsets applied to a scratch copy → `depthImageRenderer->setDepthImage` (`:2493`).
3. Hand extractor lock (`:2499`), fist-bump detection, halo/heart pipeline.
4. Shockwave gather (`:2557`); abyss game update (`:2613`).
5. Physarum CPU step (`:3349`), readback consumption (`:3406`), basin nodes (`:3373`); egg watcher (`:3419`); RD ambient reseed (`:3488`).
6. Push settings to every surface renderer (`:3505`).
7. Control-pipe read + dispatch (`:3518-4748`).
8. World-label animation, frame-rate field (`:4792`), `scheduleUpdate` (`:4786/4800`).

### 5.3 `display()` order (`Sandbox.cpp:4803-5117`)

1. `DataItem` + `TextureTracker`.
2. Water block (`:4820`): bathymetry update, grid request, then the sub-step loop (`:4841-4880`): the first sub-step measures the CFL step (1×1 readback), the rest are forced at 0.8× (amortisation; commit `82d37a4`).
3. Water/snow readbacks, `request.complete()` (`:4885-4900`).
4. `crustField->runSteps` (`:4903`) + crust readback (`:4907-4914`).
5. `reactionField->runSteps` (`:4921`), Physarum upload (`:4925`).
6. Physarum and egg grid-request drains (`:4933`, `:4968`).
7. Surface render `renderSinglePass` (`:5029-5030`), world-label draw (`:5047`), remote-server render (`:5081`).
Shadertoy adapter is stepped inside the surface renderer's pass (`ShadertoyAdapter.cpp`), hot-reload polled at `SurfaceRenderer.cpp:1094`.

### 5.4 Timing facts

- Camera 30 fps (Kinect v2) is the pacing; water sub-step count adapts per frame: cfg/flags `waterMaxSteps` (30 default), `waterSpeed` 1.0, `waterMinTimeStep`. Rendering runs at the window's vsync via Vrui.
- `frame()` is where all logic runs: **a rewrite must keep a deterministic order** because the pipe commands, grid readbacks and tool callbacks all assume the single-threaded `frame()`.

---

## 6. Linux/POSIX-only code

Searches: `grep -nE '^#include <(sys/|unistd|fcntl|signal|pthread|termios|dirent|poll|sys/select)' *.cpp *.h *.icpp`.

| item | where | what breaks on Windows |
|---|---|---|
| FIFO control pipe: `open(O_RDWR\|O_NONBLOCK)`, `fstat`, `S_ISFIFO`, `read`, `close` | `Sandbox.cpp:28-31,1773-1784,3523` | no POSIX FIFOs (named pipes differ: `\\.\pipe\` has client/server semantics); `O_RDWR` self-open trick not portable |
| `system(cmd + " >/dev/null 2>&1 &")` to run world scripts | `Sandbox.cpp:2241-2260` (`runWorldCommand`) | `/bin/sh`, `/dev/null`, `&` |
| `strcasecmp` ×62 | 33 flags `Sandbox.cpp:1019-1185`, `isToken` `:1900`, parsers `:1905-1957`, CalibrateProjector | `_stricmp` on MSVC |
| `getenv` ×3 | `Sandbox.cpp:2972, 4842, 4846` | fine (UCRT) |
| `__PRETTY_FUNCTION__` ×14, 7 files | `grep -c __PRETTY_FUNCTION__ *.cpp *.h` | GCC/Clang only; `__FUNCSIG__` on MSVC |
| `Comm::ignorePipeSignals` (SIGPIPE) | `RemoteServer.cpp:297` | library call; no SIGPIPE on Windows |
| GNU make, `-Wall -pedantic` (`makefile:81`), Vrui make fragments | `makefile` (258 lines) | needs the Vrui build system |
| Inline `__attribute__`/GCC builtins | none found (`grep -nE '__attribute__|__builtin' *.cpp *.h` → nothing) | n/a |
| libtiff | `PropertyGridCreator.cpp:39` | needs a Windows build of libtiff |
| Vrui-supplied (not in repo): X11/GLX windowing, inotify `IO::FileMonitor`, joydev/mouse, Kinect USB (libusb) | `IO::FileMonitor` use `SurfaceRenderer.cpp:810-817` | all must be replaced or ported with Vrui itself |

**Shell scripts (all of `bin/*.sh`, 2.5):** bash, `timeout`, `fuser`, `lsof`, `pgrep`, `nohup`, `mkfifo`, `mapfile`, `xrandr`, `xwininfo`, `zenity`, `python3`; state in `/tmp/arsandbox-*`; `DISPLAY=:0` and `XAUTHORITY` `.mutter-Xwaylandauth.*` (`bin/launch-exhibit.sh`).
**Python:** `bin/arcade-buttons.py` and `bin/capture-buttons.py` use `/dev/input/js0` joydev, `termios`, `tty`, `fcntl`, `select`, POSIX FIFO `os.open(O_WRONLY|O_NONBLOCK)`, `subprocess.Popen([script])` of `.sh` files. `tools/run-synth.sh` embeds Xlib through `ctypes.cdll.LoadLibrary("libX11.so.6")`. `tools/make-palettes.py`, `tools/validate-worlds.py` are stdlib-only and portable; `tools/sprites/make_atlas.py` needs Pillow; `render_creatures.py` needs Blender's `bpy`.
**Tests:** `tests/run_tests.sh` uses `g++ -std=c++17` with ASan/UBSan, 5 `_test.cpp` units (HandTracker, FistBumpDetector, Shockwave, PhysarumSim, EggTriggers) plus `TestAbyssSprites`, `TestNavClearance`, `TestSpriteDefs` (`ls tests/`); no test covers the pipe dispatcher, the water sim, the shaders or the codecs.
**Mesa/driver note:** the KB records the rig renders on a Mesa iGPU; the discrete NVIDIA GPU was unreachable under Xwayland; nothing has been seen on the physical projector (KB). GL behaviour on NVIDIA/Windows drivers is therefore **not established**.

---

## 7. Measured performance already on record

Only **one** measurement exists in the repo docs, and its scope is narrow.

- KB §4h (`AR-Sandbox-KnowledgeBase.md`): the **CFL amortisation A/B** on the synthetic stream, first 150 frames skipped: water-step median **20.0 ms → 3.2 ms**, p95 23.4 → 4.0 ms, mean sub-steps 5.75 → 6.8 (≈ 6× faster). Commit `82d37a4` ("CFL amortize") carries the change but **no numbers**; commit `9f236da` (Physarum perf) also carries no numbers. Raw logs are not in the repo.
- **How the timer measures** (`Sandbox.cpp:4841-4890`, `Realtime::TimePointMonotonic`): it wraps the CPU-side submit of the sub-step loop, **not GPU completion**. With amortisation removing the `glReadPixels` sync, "3.2 ms" is most likely submit time only. Real GPU time per frame is **not established**; there are no `GL_TIME_ELAPSED` queries in the code.
- Harness: `SARNDBOX_BENCH=1 tools/run-synth.sh 2>/tmp/bench.log` prints `BENCH frame=N ms=X steps=N leftover=X` per frame to stderr (`Sandbox.cpp:4842`). `SARNDBOX_WATER_OVERRUN` (`:4846`) is a stress knob. `tools/desktop-synth-demo.sh` loops a 10-minute demo for soak testing.
- Not measured anywhere on record: end-to-end frame rate and latency on the exhibit hardware, CPU use of FrameFilter / HandExtractor / PhysarumSim / AbyssGame, memory use, startup time, Windows/NVIDIA behaviour. No benchmark compares against upstream 5.1.
- Hardware context from the KB (`AR-Sandbox-KnowledgeBase.md:503`, "Hardware validation debt": everything shipped through 2026-07-05 is synth-validated only): Mesa iGPU renders; RTX 3050 present but not used (see 6).
- Command to list perf-related commits: `git log --oneline aa83088..HEAD | grep -iE 'perf|fast|amortiz|cfl|speed'`.

---

## 8. Size table (upstream Kreylos 5.1 vs fork additions)

**Method.** Baseline = commit `aa83088` ("Releasing version 5.1", 2026-01-23), the last upstream source commit: `git log upstream/main` shows no source change after it; all non-r-spring commits after it are docs-only. For each file present at the baseline:
`upstream kept = lines at aa83088 − deletions` and `fork added = additions`, both from `git diff --numstat aa83088 HEAD`. Files not in the baseline count wholly as fork. **Approximate for modified files**: a rewritten line counts once as deleted and once as added, so "kept" is a lower bound on unchanged upstream text and "added" an upper bound on new logic. Totals are lines (`wc -l`), not statements.
Fork delta: 212 commits after the baseline. The fork **deleted 14 upstream files**: `DEM.cpp/.h`, `DEMTool.cpp/.h`, `BathymetrySaverTool.cpp/.h`, `RainMaker.cpp/.h` and the shaders `Water2FluxAndDerivative`, `Water2Slope`, `SurfaceShadowedIlluminatedHeightMap` (.fs/.vs), `SurfaceGlobalAmbientHeightMap` (.fs/.vs).

### 8.1 By category

| category | files | lines now | upstream lines kept | fork lines added |
|---|---:|---:|---:|---:|
| C++ sources+headers (repo root) | 84 | 28120 | 14296 | 13824 |
| GLSL core shaders (share/Shaders/*.fs,*.vs) | 35 | 3348 | 1575 | 1773 |
| Shadertoy toys (share/Shaders/Shadertoys/*.fs) | 13 | 1134 | 0 | 1134 |
| stray root shaders (pr_water2bathy.fs, orig_water2bathy_v15.fs) | 2 | 115 | 0 | 115 |
| unit tests (tests/) | 13 | 1647 | 0 | 1647 |
| tools/ (C++, Python, sh; incl. tools/sprites) | 8 | 2642 | 0 | 2642 |
| bin/ (sh, py, json) | 37 | 2504 | 0 | 2504 |
| etc/ (cfg, cpt, lists, atlas.json) | 30 | 1156 | 10 | 1146 |
| makefile + Config.h.template | 2 | 291 | 269 | 22 |

### 8.2 C++ by subsystem

| subsystem | files | lines now | upstream lines kept | fork lines added |
|---|---:|---:|---:|---:|
| App shell: Sandbox.cpp/.h (frame loop, pipe, cfg, UI, tools glue) | 2 | 5740 | 1797 | 3943 |
| Water sim: WaterTable2, WaterRenderer | 4 | 1806 | 1727 | 79 |
| Surface/depth render: SurfaceRenderer, DepthImageRenderer, ElevationColorMap, Shader, ShaderHelper, TextureTracker | 12 | 3129 | 2192 | 937 |
| Sensor pipeline: FrameFilter, HandExtractor, FindBlobs, PropertyGridCreator | 8 | 2464 | 2327 | 137 |
| Interaction logic: HandTracker, FistBumpDetector, FistBumpTypes, Shockwave, EggTriggers | 9 | 1552 | 0 | 1552 |
| Tools: GlobalWaterTool, LocalWaterTool, SandSculptTool | 6 | 576 | 405 | 171 |
| GPU overlays: CrustField, ReactionField, PhysarumField, ShadertoyAdapter | 8 | 2415 | 0 | 2415 |
| CPU sim: PhysarumSim | 2 | 666 | 0 | 666 |
| Abyss game: AbyssGame, NavField, AbyssSpriteAtlas, AbyssSpriteDefs | 8 | 3924 | 0 | 3924 |
| Remote streaming: RemoteServer/Client, SandboxClient, Intra/Inter compressors+decompressors, Huffman*, Bit*, Pixel, Types | 23 | 4900 | 4900 | 0 |
| Calibration tool: CalibrateProjector | 2 | 948 | 948 | 0 |

Upstream-only subsystems (remote streaming + calibration, 5,848 lines) are untouched by the fork; the fork's weight is `Sandbox.cpp` (+3,943), the abyss game (3,924), the GPU overlay fields (2,415), Physarum (666), interaction logic (1,552) and the surface renderer (+937).
**Pure-logic subset** (no GL/Vrui/Misc/Geometry/Math/IO/Threads/Comm/Kinect/Images/Video/Realtime include): 7,461 of 28,120 C++ lines by direct include; the rest, 20,659 lines, includes at least one library header.
Reproduce: `for f in *.cpp *.h *.icpp; do grep -qE '^#include <(GL|Vrui|GLMotif|Misc|Geometry|Math|IO|Threads|Comm|Kinect|Images|Video|Realtime)/' $f || wc -l $f; done | awk '{s+=$1} END{print s}'`.

### 8.3 C++ by file

Columns: lines now, lines at 5.1, upstream kept, fork added, origin (`upstream` = in 5.1, `upstream, modified`, `fork-new`), executables built from it (S = SARndbox, Cl = SARndboxClient, C = CalibrateProjector).

| file | now | 5.1 base | upstream lines kept | fork lines added | origin | in exe |
|---|---:|---:|---:|---:|---|---|
| Sandbox.cpp | 5252 | 2146 | 1524 | 3728 | upstream, modified | S |
| AbyssGame.cpp | 2708 | - | 0 | 2708 | fork-new | S |
| SandboxClient.cpp | 1614 | 1614 | 1614 | 0 | upstream | Cl |
| SurfaceRenderer.cpp | 1361 | 1128 | 706 | 655 | upstream, modified | S |
| WaterTable2.cpp | 1291 | 1224 | 1222 | 69 | upstream, modified | S |
| HandExtractor.cpp | 987 | 902 | 895 | 92 | upstream, modified | S |
| CalibrateProjector.cpp | 809 | 809 | 809 | 0 | upstream | C |
| ShadertoyAdapter.cpp | 808 | - | 0 | 808 | fork-new | S |
| ReactionField.cpp | 602 | - | 0 | 602 | fork-new | S |
| NavField.cpp | 523 | - | 0 | 523 | fork-new | S |
| PhysarumSim.cpp | 495 | - | 0 | 495 | fork-new | S |
| Sandbox.h | 488 | 282 | 273 | 215 | upstream, modified | S |
| PropertyGridCreator.cpp | 451 | 434 | 431 | 20 | upstream, modified | S |
| RemoteServer.cpp | 412 | 412 | 412 | 0 | upstream | S |
| EggTriggers.cpp | 388 | - | 0 | 388 | fork-new | S |
| ElevationColorMap.cpp | 376 | 181 | 179 | 197 | upstream, modified | S,Cl |
| FrameFilter.cpp | 365 | 365 | 364 | 1 | upstream, modified | S |
| DepthImageRenderer.cpp | 354 | 380 | 354 | 0 | upstream, modified | S |
| InterFrameDecompressor.cpp | 353 | 353 | 353 | 0 | upstream | Cl |
| FistBumpDetector.cpp | 341 | - | 0 | 341 | fork-new | S |
| CrustField.cpp | 306 | - | 0 | 306 | fork-new | S |
| AbyssGame.h | 301 | - | 0 | 301 | fork-new | S |
| RemoteClient.cpp | 295 | 295 | 295 | 0 | upstream | Cl |
| IntraFrameDecompressor.cpp | 281 | 281 | 281 | 0 | upstream | Cl |
| WaterTable2.h | 240 | 230 | 230 | 10 | upstream, modified | S |
| InterFrameCompressor.cpp | 224 | 224 | 224 | 0 | upstream | S |
| IntraFrameCompressor.cpp | 217 | 217 | 217 | 0 | upstream | S |
| Shader.cpp | 212 | 212 | 212 | 0 | upstream | S,Cl |
| HuffmanBuilder.cpp | 209 | 209 | 209 | 0 | upstream | S,Cl |
| HandTracker.cpp | 200 | - | 0 | 200 | fork-new | S |
| WaterRenderer.cpp | 195 | 195 | 195 | 0 | upstream | S |
| LocalWaterTool.cpp | 189 | 187 | 187 | 2 | upstream, modified | S |
| SurfaceRenderer.h | 186 | 139 | 122 | 64 | upstream, modified | S |
| FindBlobs.icpp | 182 | 182 | 182 | 0 | upstream | S |
| HandExtractor.h | 182 | 164 | 158 | 24 | upstream, modified | S |
| PhysarumField.cpp | 177 | - | 0 | 177 | fork-new | S |
| Shader.h | 176 | 176 | 176 | 0 | upstream | S,Cl |
| ShadertoyAdapter.h | 176 | - | 0 | 176 | fork-new | S |
| PhysarumSim.h | 171 | - | 0 | 171 | fork-new | S |
| SandboxClient.h | 166 | 166 | 166 | 0 | upstream | Cl |
| ReactionField.h | 146 | - | 0 | 146 | fork-new | S |
| CalibrateProjector.h | 139 | 139 | 139 | 0 | upstream | C |
| EggTriggers.h | 138 | - | 0 | 138 | fork-new | S |
| RemoteServer.h | 137 | 137 | 137 | 0 | upstream | S |
| Shockwave.cpp | 137 | - | 0 | 137 | fork-new | S |
| RemoteClient.h | 131 | 131 | 131 | 0 | upstream | Cl |
| AbyssSpriteAtlas.cpp | 128 | - | 0 | 128 | fork-new | S |
| DepthImageRenderer.h | 128 | 129 | 128 | 0 | upstream, modified | S |
| BitSource.h | 124 | 124 | 124 | 0 | upstream | S,Cl |
| PropertyGridCreator.h | 115 | 115 | 115 | 0 | upstream | S |
| CrustField.h | 113 | - | 0 | 113 | fork-new | S |
| HuffmanDecoder.h | 104 | 104 | 104 | 0 | upstream | S,Cl |
| BitSink.h | 103 | 103 | 103 | 0 | upstream | S |
| FrameFilter.h | 103 | 103 | 103 | 0 | upstream | S |
| NavField.h | 103 | - | 0 | 103 | fork-new | S |
| HuffmanBuilder.h | 100 | 100 | 100 | 0 | upstream | S,Cl |
| GlobalWaterTool.cpp | 97 | 93 | 86 | 11 | upstream, modified | S |
| SandSculptTool.cpp | 97 | - | 0 | 97 | fork-new | S |
| Shockwave.h | 96 | - | 0 | 96 | fork-new | S |
| TextureTracker.cpp | 95 | 95 | 95 | 0 | upstream | S,Cl |
| FistBumpTypes.h | 93 | - | 0 | 93 | fork-new | S |
| PhysarumField.h | 87 | - | 0 | 87 | fork-new | S |
| FistBumpDetector.h | 85 | - | 0 | 85 | fork-new | S |
| AbyssSpriteDefs.cpp | 84 | - | 0 | 84 | fork-new | S |
| WaterRenderer.h | 80 | 80 | 80 | 0 | upstream | S |
| FindBlobs.h | 79 | 79 | 79 | 0 | upstream | S |
| ElevationColorMap.h | 77 | 58 | 56 | 21 | upstream, modified | S,Cl |
| LocalWaterTool.h | 77 | 77 | 77 | 0 | upstream | S |
| HandTracker.h | 74 | - | 0 | 74 | fork-new | S |
| HuffmanEncoder.h | 73 | 73 | 73 | 0 | upstream | S |
| ShaderHelper.cpp | 70 | 70 | 70 | 0 | upstream | S |
| AbyssSpriteAtlas.h | 66 | - | 0 | 66 | fork-new | S |
| InterFrameDecompressor.h | 65 | 65 | 65 | 0 | upstream | Cl |
| IntraFrameDecompressor.h | 64 | 64 | 64 | 0 | upstream | Cl |
| IntraFrameCompressor.h | 63 | 63 | 63 | 0 | upstream | S |
| TextureTracker.h | 62 | 62 | 62 | 0 | upstream | S,Cl |
| SandSculptTool.h | 61 | - | 0 | 61 | fork-new | S |
| InterFrameCompressor.h | 60 | 60 | 60 | 0 | upstream | S |
| GlobalWaterTool.h | 55 | 55 | 55 | 0 | upstream | S |
| Types.h | 43 | 43 | 43 | 0 | upstream | S,Cl |
| ShaderHelper.h | 32 | 32 | 32 | 0 | upstream | S |
| Bits.h | 31 | 31 | 31 | 0 | upstream | S,Cl |
| Pixel.h | 31 | 31 | 31 | 0 | upstream | S,Cl |
| AbyssSpriteDefs.h | 11 | - | 0 | 11 | fork-new | S |
| **total (84 files)** | **28120** | | **14296** | **13824** | | |

---

## 9. Gaps (what this inventory could not establish)

1. **Kinect v2 intrinsics source**: the reader is inside `libKinect.so`; no per-serial file for the rig serial exists in the installed directory (3.6).
2. **Vrui/Kinect library internals** (FileMonitor implementation, camera threads and priorities, ScriptExecutorTool, CommandDispatcher behaviour): no source here.
3. **GPU time per frame**: the only benchmark times CPU submit (7); no GPU timer queries exist.
4. **Physical hardware behaviour**: nothing on record from the projector, NVIDIA GPU or Windows.
5. **Arcade button numbers** were not captured on the real hardware as far as the repo shows (`AR-Sandbox-KnowledgeBase.md:519` lists capture as pending; JSON and code defaults disagree, 2.6).
6. **How `etc/vrui-app-SARndbox.cfg` is installed** for Vrui to read it (not in the repo; KB says `~/.config/Vrui-14.1/Applications/SARndbox.cfg`).
7. **No test covers** the pipe dispatcher, water sim, shaders, compressors or wire protocol.
8. **Qualified-name counts are lower bounds** (typedef'd Vrui/Geometry types, unqualified GL calls).
9. `etc/alist.txt`: no consumer found by grep; whether anything outside the repo reads it is not established.
