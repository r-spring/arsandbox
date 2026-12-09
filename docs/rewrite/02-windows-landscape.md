# 02 — Windows platform landscape for a rewrite of the AR Sandbox (December 2026)

Worker card 1c561b for orchestrator b181df. Facts about the Windows platform side only; no design.

## How to read the sources

- **All sources were read on 2026-12-09.** Each bullet ends with `[URL; route]`.
- **Routes:** `WF` = WebFetch (page opened by a Haiku subagent). `API` = WebFetch of `api.github.com` JSON. `PW` = `pw-fetch` (Playwright). `WS` = WebSearch result snippet only (page not opened; weaker evidence). `local` = file in this repository.
- **[inference]** marks my own reasoning, not a source statement. **[unverified]** marks something I could not confirm.
- The "year missing" problem: GitHub release pages show "15 Nov" without a year. Where the GitHub API gave a full timestamp I use that.
- Sources that failed are listed in the last section.

---

## 1. Depth cameras on Windows

Context numbers (what the rig needs): 30 fps depth, CPU filtering, factory depth intrinsics wanted for the projector calibration. The current Kinect v2 depth image is 512x424 [https://raw.githubusercontent.com/OpenKinect/libfreenect2/master/include/libfreenect2/frame_listener.hpp; WF: "512x424 float, unit: millimeter"].

### 1.1 Kinect v1 (Xbox 360 Kinect / Kinect for Windows v1)

- **Windows routes:** (a) Kinect for Windows SDK 1.8, (b) libfreenect via libusbK.
- **SDK 1.8 install:** download `KinectSDK-v1.8-Setup.exe` (222.4 MB), version 1.8.0.595, page dated 7/15/2024. Listed OS: Windows Embedded Standard 7, Windows 7, 8, 8.1; no Windows 10/11. Needs a dedicated USB 2.0 bus, Visual Studio 2010/2012 for development [https://www.microsoft.com/en-us/download/details.aspx?id=40278; WF]. Whether it works on Windows 10/11 is not on the page [unverified].
- **libfreenect route:** "Use Zadig to install the libusbK driver for each device you wish to use"; libusb needs ≥ 1.0.22 on Windows; examples need pthreads-win32 [https://github.com/OpenKinect/libfreenect; WF]. Zadig is a driver-replacement GUI, so this is a technical step for a non-technical user [inference].
- **SDK licence:** the download page carries no EULA text [https://www.microsoft.com/en-us/download/details.aspx?id=40278; WF]; EULA terms [unverified].
- **libfreenect licence:** "dual Apache v2/GPL v2 license" [https://github.com/OpenKinect/libfreenect; WF].
- **Maintenance:** libfreenect: no GitHub releases listed on the repo page; last commit 2024-01-06 ("properly support both new and old cython") [https://api.github.com/repos/OpenKinect/libfreenect/commits?per_page=1; API]. Microsoft stopped selling the original Kinect for Windows sensor in 2015 ("we will be phasing out the sale of the original Kinect for Windows sensor in 2015") [Microsoft archived blog "Original Kinect for Windows sensor sales to end in 2015"; WF — URL not recorded by the agent, [unverified] link].
- **Intrinsics:** SDK 1.8 / libfreenect: not checked [unverified]. The Microsoft comparison page says calibration data is supported on both Kinect generations ("OpenCV compatible camera model calibration") [https://learn.microsoft.com/en-us/azure/kinect-dk/windows-comparison; WF].
- **Depth resolution/rate:** not fetched for v1 [unverified]. Kreylos recommends a used v1 [see §6].
- **Buyable new:** no (sales ended 2015 per above). Used market only [inference].

### 1.2 Kinect v2 (Xbox One Kinect / Kinect for Windows v2) — the rig's camera

- **Microsoft SDK 2.0:** `KinectSDK-v2.0_1409-Setup.exe` (275.8 MB), version 2.0.1410.19000, page dated 7/15/2024. Listed OS: Windows 8, 8.1, Embedded 8 Standard (Windows 10/11 not listed). Needs "USB 3.0 controller dedicated to the Kinect for Windows v2 sensor" (extra adapter "Gen-2"), Visual Studio 2012/2013 [https://www.microsoft.com/en-us/download/details.aspx?id=44561; WF]. No EULA/redistribution text and no retirement notice on the page [same URL; WF].
- **Windows 11:** no official statement found. A Microsoft Q&A moderator (Nov 2025) reportedly said Windows 11 was not added to the supported list; user reports of problems are anecdotal [WS snippets only].
- **Sensor discontinued:** Microsoft: "starting today, we will no longer be producing Kinect for Windows v2 sensors" (2015), and "our support for the Kinect for Windows v2 sensor remains unchanged" [Microsoft archived blog "Microsoft to consolidate the Kinect for Windows experience around a single sensor"; WF — exact URL not recorded by the agent].
- **Depth:** 512x424 @ 30 fps; RGB 1920x1080 @ 30 fps; "USB 3.1 gen 1"; external power supply [https://learn.microsoft.com/en-us/azure/kinect-dk/windows-comparison; WF].
- **Intrinsics from the SDK:** `ICoordinateMapper::GetDepthCameraIntrinsics()` returns a `CameraIntrinsics` (focal length X/Y, principal point X/Y, radial distortion 2nd/4th/6th order) [https://learn.microsoft.com/en-us/previous-versions/windows/kinect/getdepthcameraintrinsics; WF for the method; struct fields from WS snippet].
- **libfreenect2 (open driver):**
  - Windows steps: install UsbDk **or** libusbK via Zadig (≥ 3.0.7.0, never both); build from source with CMake (libusb ≥ 1.0.20, TurboJPEG, GLFW); named generators VS 2013/2015/2019; Zadig step targets "Xbox NUI Sensor" (VID 045E, PID 02C4 or 02D8) [https://github.com/OpenKinect/libfreenect2; WF]. Not a no-driver-step install [inference].
  - USB: "USB 2 is not supported"; Intel and NEC USB 3.0 controllers "known to work"; ASMedia "known to not work"; VMs "likely do not work" [same; WF].
  - Licence: repo root has files `APACHE20` and `GPL2`; the README has no licence section and the dual-licence wording is **[unverified]** [https://raw.githubusercontent.com/OpenKinect/libfreenect2/master/README.md; WF].
  - Maintenance: latest release v0.2.1, 2021-08-06; last commit on master 2020-03-01 (README edit) [https://api.github.com/repos/OpenKinect/libfreenect2/releases/latest and /commits; API]. Effectively unmaintained for 6+ years [inference].
  - Intrinsics: `Freenect2Device::getIrCameraParams()` returns `IrCameraParams {fx, fy, cx, cy, k1, k2, k3, p1, p2}` (factory values read from the device) [https://raw.githubusercontent.com/OpenKinect/libfreenect2/master/include/libfreenect2/libfreenect2.hpp; WF]. Depth frame is float millimetres [frame_listener.hpp; WF].
  - Windows platform claim: "Windows 7 (buggy), Windows 8, Windows 8.1, and probably Windows 10" [https://github.com/OpenKinect/libfreenect2; WF]. Windows 11 not stated.
- **Buyable new:** no (production ended 2015 per Microsoft). Used market only [inference].

### 1.3 Azure Kinect DK (K4A) — end of life

- **Status:** "End of Production of Azure Kinect DK" on Aug 17, 2023 [https://github.com/microsoft/Azure-Kinect-Sensor-SDK/blob/develop/microsoft-support.md; WF]. SDK retirement date 8/17/2024 per Microsoft lifecycle [https://learn.microsoft.com/en-us/lifecycle/products/azure-kinect-sdk; WF] (GitHub servicing page says Aug 16, 2024 — one-day difference as read). Repo archived Aug 22, 2024, read-only; last commit 2024-07-03; latest tag v1.4.2 (Jun 21, 2024) [https://github.com/microsoft/Azure-Kinect-Sensor-SDK; WF + API].
- **Licence:** MIT (SDK) [same; WF].
- **Windows steps:** Windows 10 1803 (build 17134) or later, x64, dedicated USB3 port; "known compatibility issues with USB Host controllers"; flashing white LED = no USB 3.0 data link [https://learn.microsoft.com/en-us/previous-versions/azure/kinect-dk/system-requirements and hardware-specification; WF]. SDK installer steps not fetched [unverified].
- **Depth modes:** NFOV unbinned 640x576 (0/5/15/30 fps), NFOV 2x2 binned 320x288 (same), WFOV 2x2 binned 512x512 (0/5/15/30), WFOV unbinned 1024x1024 (0/5/15) [https://learn.microsoft.com/en-us/previous-versions/azure/kinect-dk/hardware-specification; WF].
- **Intrinsics:** factory-calibrated; `k4a_device_get_calibration()` → `k4a_calibration_t`, plus `k4a_calibration_2d_to_3d` / `3d_to_2d` [https://raw.githubusercontent.com/microsoft/Azure-Kinect-Sensor-SDK/develop/include/k4a/k4a.h; WF; hardware-specification page for "calibrated at the factory"].
- **Buyable new:** no. Sales were "until the end of October 2023 or until supplies last" [WS snippet only]. Used only [inference].
- **Microsoft recommended replacement:** the lifecycle page links to "Migration guidance to partner ecosystem"; the Tech Community post is behind a Microsoft login wall and was not read, so a Microsoft statement naming Orbbec is **[unverified]**. Orbbec's own page says "Microsoft announced the end of sale and transfer of the Azure Kinect DK to a partner system in Aug 2023" and calls Femto Bolt "the commercial alternate to Microsoft's Azure Kinect DK" [https://www.orbbec.com/products/tof-camera/femto-bolt/ and Orbbec comparison page; WF].

### 1.4 Azure Kinect successors: Orbbec Femto Bolt / Femto Mega

- **Hardware:** both ToF. Femto Bolt: "Up to 1024X1024@15fps (WFOV), 640X576@30fps (NFOV)"; RGB up to 3840x2160; USB 3.2 Type-C Gen 1 [https://www.orbbec.com/products/tof-camera/femto-bolt/; WF — the page's RGB fps rows disagree with each other]. Femto Mega: same depth; RGB up to 3840x2160@25; USB 3.0 Type-C or Ethernet/PoE+ [https://www.orbbec.com/products/tof-camera/femto-mega/; WF].
- **Windows steps:** two routes. (1) Orbbec SDK v2 native (installer `OrbbecSDK_vx.x.x_win64.exe`, Windows 10+; run the `obsensor_metadata_win10` registration script, otherwise "timestamps can be abnormal") [https://github.com/orbbec/OrbbecSDK_v2; WF]. (2) K4A wrapper: replace `k4a.dll`, `k4arecord.dll`, `OrbbecSDK.dll`, `depthengine_2_0.dll` in an Azure-Kinect app, no recompile; metadata script run from an Administrator PowerShell [WS snippet of Orbbec docs; wrapper repo https://github.com/orbbec/OrbbecSDK-K4A-Wrapper; WF]. Both need an admin step [inference].
- **Licence:** wrapper MIT [WF]; Orbbec SDK v2 MIT plus third-party licences, and an EULA file in the repo [https://github.com/orbbec/OrbbecSDK_v2; WF] (EULA text not read [unverified]).
- **Maintenance:** wrapper latest v2.0.12, 2026-05-12 (OrbbecSDK-K4A-Wrapper — note the hyphenated repo name; the underscore URL 404s) [API]. Orbbec SDK v2 latest v2.10.6, 2026-09-30 [API]. Active [inference].
- **Firmware floor (wrapper):** Femto Bolt 1.1.2 min / 1.1.3 recommended; Femto Mega 1.3.0 / 1.3.1 [https://github.com/orbbec/OrbbecSDK-K4A-Wrapper; WF].
- **Intrinsics:** through the wrapper the K4A calibration API is available by design (it presents `k4a_*` functions) [inference from the wrapper's purpose; not tested]. Native SDK API names (`getCameraParam`/`OBCameraParam`) were not found on the pages read [unverified].
- **Buyable new:** both have current product pages with buy links; price and stock not shown [WF]. Availability itself [unverified].

### 1.5 Intel RealSense (D400 family)

- **Owner:** the depth-camera unit was spun out of Intel in July 2025 [WS snippets of TechCrunch/others]. On 2026-09-22 Cognex announced it would buy RealSense for about $600 million; close expected Q4 2026, subject to regulatory clearance; Intel keeps ~20% [https://siliconangle.com/2026/09/22/machine-vision-company-cognex-buys-intel-robotics-spinoff-realsense-for-600m/; WF]. `realsenseai.com` says "RealSense is now part of Cognex" with footer "© 2026 RealSense, Inc." [https://www.realsenseai.com/; WF]. Closing status as of today [unverified]. Press release PDF could not be text-extracted.
- **SDK:** librealsense, Apache-2.0. Repo moved to the `realsenseai` GitHub org (old URL redirects, "we cannot guarantee how long") [https://github.com/IntelRealSense/librealsense; WF]. Latest release v2.59.2, titled "RealSense SDK 2.0 beta (v2.59.2)", published 2026-11-15 [API]. Actively maintained [inference].
- **Windows steps:** download the SDK bundle from Releases, plug in the camera, run RealSense Viewer; details in `doc/installation_windows.md` / `distribution_windows.md` (not read) [https://github.com/IntelRealSense/librealsense; WF]. No manual driver-replacement step is documented on the page [unverified beyond that].
- **Cameras named in the README:** D555 PoE, D457 GMSL, D455, D435if, D405. Legacy F200/R200/LR200/ZR300 → v1.12.1 legacy release [same; WF]. Product page lists D405, D415, D430 series (D436, D435f, D435if, D435, D435i), D450 series (D456, D457, D455f, D455), D555, D585 Pro. No model marked discontinued; no prices [https://www.realsenseai.com/products; WF].
- **Depth:** D435 up to 1280x720; "up to 90 fps" [WS snippets of Intel ARK / certificate]; the mode tables are in Intel's D400 datasheet 337029-017 (Aug 2025), not read [unverified]. Ideal range D415 40 cm–3 m; D455 60 cm–6 m [products page; WF].
- **USB:** USB 3.x for full modes [datasheet, not read; WS only].
- **Intrinsics:** the README says the SDK provides intrinsic and extrinsic calibration [WF]; the function names (`get_intrinsics`, `rs2_deproject_pixel_to_point`) were **not on the page** [unverified]. C++ `<librealsense2/rs.hpp>`, `rs2::pipeline`, `get_distance(x,y)` shown [WF].
- **Buyable new:** product line is listed as current on the vendor site; stock/prices not shown [WF]. Brand/product continuity after the Cognex close [unverified]. The structured-light/stereo principle differs from ToF, so noise and sunlight behaviour differ from Kinect v2 [inference].
- **vcpkg:** port `realsense2` 2.59.2, supports `!uwp & !(windows & arm)` [https://vcpkg.link/ports/realsense2; WF].

### 1.6 Orbbec Gemini / Astra (Orbbec SDK v2)

- **Devices in SDK v2:** Gemini 305/345, Gemini 330 series (330, 330L, 335, 335L, 336, 336L, 335Le, 335Lg, 338Lg, 338Le), Gemini 2 / 2 L, 215/210, Femto Bolt/Mega/Mega I, Astra 2, Astra mini Pro / mini S Pro. **Not supported in v2:** Gemini 2 XL, Astra+, Astra Pro Plus [https://github.com/orbbec/OrbbecSDK_v2; WF].
- **Legacy:** SDK v2 dropped Orbbec's legacy "OpenNI protocol" devices; they stay on SDK v1 (bug fixes, v1.10.37) [https://github.com/orbbec/OrbbecSDK; WF].
- **Licence:** MIT + third-party; EULA file present (not read) [WF].
- **Windows steps:** installer exe; metadata registration script; UVC devices need no extra driver; legacy OpenNI devices use a bundled driver (v1) [https://github.com/orbbec/OrbbecSDK_v2 and OrbbecSDK; WF].
- **Maintenance:** v2.10.6, 2026-09-30 [API]; "team does not accept external contributions for new functions" [WF]. Active [inference].
- **Depth specs (vendor pages):** Gemini 335Lg: up to 1280x800@30 / 848x480@60, range 0.17–20 m+, USB3/GMSL2 [https://www.orbbec.com/gemini-335/; WF]. Gemini 338Le: 1280x800@30, Gigabit Ethernet PoE [https://www.orbbec.com/gemini-338le/; WF]. Astra 2: up to 1600x1200@30, 0.6–8 m, USB 3.0 Type-C, "released in 2023" [https://www.orbbec.com/products/structured-light-camera/astra-2/; WF]. Gemini 2 page 404 [WF].
- **Intrinsics:** SDK supports camera parameters; API names not on the page [unverified].
- **Buyable new:** pages exist, 338Lg/338Le tagged "NEW"; no prices, stock unknown [WF].
- **vcpkg:** no `orbbec-sdk`/`orbbecsdk` port found (404 on vcpkg.link and vcpkg.io; WS found none). Orbbec docs use `find_package(OrbbecSDK)` with `OrbbecSDK_DIR` [WS snippet of orbbec.github.io/OrbbecSDK].

### 1.7 One C/C++ API over several cameras

- **Nothing off the shelf found** that covers libfreenect2 + librealsense + Orbbec SDK. OpenNI2 is unmaintained ("This repository is no longer maintained") [https://github.com/OpenNI/OpenNI2; WF]; orbbec/OpenNI2 404s [WF]. Orbbec SDK v2 dropped its OpenNI-protocol devices.
- **The nearest real shim** is the Orbbec K4A wrapper (Orbbec devices behind the Azure Kinect API) [above].
- **Inference (design-relevant, not a source claim):** the three SDKs all deliver depth frames as arrays plus intrinsics, and a small in-app interface (`open / start / get_depth_frame / get_intrinsics`) with one backend each is a plausible shape; Kinect v2 needs the libfreenect2 or Microsoft SDK 2.0 backend, which have different driver and licence stories (see §6). Rough scale of one backend is not estimated here.
- **Driver/licence mix to note:** libfreenect2 needs a libusbK/UsbDk driver swap (Zadig) that disables the camera for Microsoft's SDK; the two Kinect v2 stacks are therefore effectively exclusive per machine [inference from "Zadig installs libusbK" + SDK uses its own driver; not tested].

---

## 2. Window, context and GPU API

### 2.1 SDL3 vs GLFW

| Need | SDL3 | GLFW |
|---|---|---|
| Latest | 3.4.22, tag `release-3.4.22` (Dec 1, 2026 asset times) [https://github.com/libsdl-org/SDL/releases; WF] | 3.5.1, "Released on July 31, 2026" [https://www.glfw.org/; WF] |
| Licence | zlib-style text, "Copyright (C) 1997-2026" (licence name is my identification) [https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt; WF] | "zlib/libpng license" [https://www.glfw.org/; WF] |
| Full screen on a chosen monitor | `SDL_GetDisplays()` lists display IDs; `SDL_SetWindowFullscreen()` is borderless desktop mode by default; `SDL_SetWindowFullscreenMode()` picks an exclusive mode; the request is "asynchronous on some windowing systems" (`SDL_SyncWindow()` blocks) [https://wiki.libsdl.org/SDL3/SDL_SetWindowFullscreen, SDL_SetWindowFullscreenMode, SDL_GetDisplays; WF] | `glfwGetMonitors()` (primary first); full-screen window created on a monitor; on disconnect "all windows that are full screen on it will be switched to windowed mode" [https://www.glfw.org/docs/latest/monitor_guide.html; WF]. `glfwSetWindowMonitor` is not mentioned on the page read |
| DPI | `SDL_GetWindowPixelDensity()` (ratio of pixel size to window size) [https://wiki.libsdl.org/SDL3/SDL_GetWindowPixelDensity; WF] | content scale = "ratio between the current DPI and the platform's default DPI"; `GLFW_SCALE_TO_MONITOR` applies on Windows [https://www.glfw.org/docs/latest/window_guide.html; WF] |
| Vsync | `SDL_GL_SetSwapInterval`: 0 immediate, 1 vsync, -1 adaptive (retry with 1 if -1 fails) [https://wiki.libsdl.org/SDL3/SDL_GL_SetSwapInterval; WF] | not fetched [unverified] |
| Compat profile | `SDL_GL_CONTEXT_PROFILE_COMPATIBILITY`; profile mask default is platform dependent [https://wiki.libsdl.org/SDL3/SDL_GLProfile, SDL_GLAttr; WF] | `GLFW_OPENGL_COMPAT_PROFILE`; below GL 3.2 use `GLFW_OPENGL_ANY_PROFILE` [window guide; WF] |
| Joystick | `SDL_GetJoysticks`, `SDL_OpenJoystick`, `SDL_GetJoystickAxis` (-32768..32767), `SDL_EVENT_JOYSTICK_BUTTON_DOWN/UP` [wiki.libsdl.org pages; WF] | `glfwGetJoystickAxes/Buttons/Hats`, `glfwGetGamepadState` [https://www.glfw.org/docs/latest/input_guide.html; WF] |

- Multi-monitor with different refresh rates: no authoritative note found [unverified]. Microsoft's flip-model guidance: "Flip model presents go as far as making windowed mode effectively equivalent or better when compared to the classic 'fullscreen exclusive' mode", and apps should "reconsider whether [they] actually need a fullscreen exclusive mode" [https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/for-best-performance--use-dxgi-flip-model; WF]. Borderless full screen on the projector is therefore the Microsoft-recommended route (applies to D3D/DXGI swap chains; whether an OpenGL window gets the same treatment is not stated) [inference on the GL part].
- Inference: both libraries cover the need; SDL3 additionally has the joystick/gamepad layer and a clear display-enumeration API in one package, which matters for §5.

### 2.2 OpenGL on current Windows drivers

- **Compatibility contexts exist:** Intel KB 000103355 (last reviewed 09/22/2026) is about Windows 11 and "an OpenGL 4.6 compatibility context", warns about legacy-call debug messages, and says the affected Intel UHD product "is in legacy mode" and "will receive driver updates only for critical issues" [https://www.intel.com/content/www/us/en/support/articles/000103355.html; WF]. AMD: Adrenalin 25.3.1 on an RX 7900 XT reported `GL_VERSION: 4.6.0 Compatibility Profile Context 25.3.1` (third-party Geeks3D log, Mar 2025 — newest data point found) [WS snippet]. NVIDIA: only old text ("fully supports the ARB_compatibility extension") and a forum log of a 4.6 compatibility context on Windows [WS snippets]. No 2026 AMD/NVIDIA release note statement found [unverified].
- **GLSL `#version 120` accepted by those compat contexts:** not confirmed by any source read [unverified]. [inference] A 4.6 compatibility context is specified to accept older GLSL versions, and the app runs on Mesa today with the same shaders, but this must be tested on a real Intel, AMD and NVIDIA Windows machine.
- **`GL_ARB_texture_rectangle`:** search snippet of the OpenGL wiki says "Core since version 3.1", while the same snippet's infobox says "Core in version 4.6" — conflicting; whether `sampler2DRect` works in the compat profile is not settled by what I read [https://www.opengl.org/wiki/Rectangle_Texture; WS]. Khronos wiki pages could not be read (403 / Cloudflare challenge).
- **Compute shaders:** [unverified from sources] — memory only: GL 4.3. Not needed by today's fragment-shader design.
- **Windows on ARM / GL-over-D3D12:** Microsoft's OpenCL/OpenGL compatibility pack supports "OpenGL version 3.3 and earlier" [https://devblogs.microsoft.com/directx/announcing-the-opencl-and-opengl-compatibility-pack-for-windows-10-on-arm/; WS snippet]. Mesa's d3d12 driver: "full desktop OpenGL 3.3 support on devices that only support D3D12" [https://docs.mesa3d.org/drivers/d3d12.html; WF]. Neither statement says anything about the compatibility profile or GLSL 1.20 [inference: do not count on legacy features there].
- **Intel legacy note matters:** Intel UHD parts in "legacy mode" get only critical driver fixes [Intel KB above; WF]; a long-lived GL 4.x compatibility path is therefore not a safe bet on old Intel iGPUs [inference].

### 2.3 Alternatives and cost for ~36 GLSL fragment shaders

All cost numbers below are **inference**; sources only describe the tools.

- **wgpu** (Rust): latest release v31.0.1 (Dec 5; year inferred 2026) [https://github.com/gfx-rs/wgpu/releases; WF]. Its shader translator `naga` lists GLSL input as "secondary support", "GLSL 440+ and Vulkan semantics only"; WGSL and SPIR-V are primary [https://github.com/gfx-rs/wgpu/tree/trunk/naga; WF]. So `#version 120` / `sampler2DRect` shaders are below the floor and would be rewritten to WGSL (or GLSL 450). Texture rectangles have no direct WGSL equivalent; normalized-coordinate 2D textures would be used [inference]. Backends include D3D12 and Vulkan [inference from wgpu's purpose].
- **Vulkan:** `glslang` lists target `EShTargetVulkan_1_0/1_1` and `EShTargetOpenGL_450`; legacy `#version 120` is not mentioned on the page [https://github.com/KhronosGroup/glslang; WF]. Vulkan needs `#version 450`-style shaders (`layout(location)` etc.), render passes/pipelines, descriptor sets. Highest code cost; float32 render-target ping-pong is supported [inference].
- **Direct3D 11/12:** HLSL rewrite of every shader; SPIRV-Cross converts SPIR-V to GLSL/HLSL/MSL [https://github.com/KhronosGroup/SPIRV-Cross; WF] but input must be SPIR-V (so the same GLSL ≥ 450 prerequisite). D3D11 is the simplest of the three for float-texture ping-pong [inference]. Windows-only.
- **sokol_gfx + sokol-shdc:** "shader-cross-compiler and code-generator for sokol_gfx.h" [https://github.com/floooh/sokol-tools; WF]; detail not read.
- **bgfx, Diligent Engine:** not fetched [unverified].
- **Stay on OpenGL 4.x compat/core:** lowest effort (shaders keep working or need small `#version` edits); risk is §2.2 (Intel legacy, no Windows-ARM/D3D12 path beyond GL 3.3).
- A reasonable minimum for any port: the shaders need `#version` upgrade + `texture2DRect→texture` etc.; 36 shaders at a few minutes to a few hours each [inference, no source].

### 2.4 Hybrid laptops: pick the discrete GPU

- **NVIDIA:** export `NvOptimusEnablement`, "a 32-bit DWORD"; `_declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;`; "A value of `0x00000001` indicates that rendering should be performed using High Performance Graphics" [https://docs.nvidia.com/gameworks/content/technologies/desktop/optimus.htm (redirected to archive.docs.nvidia.com); WF].
- **AMD:** `extern "C" { _declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 0x00000001; }` — "Executable should be statically linked. Adding the above piece of code in a dynamically linked library will not work"; applies to DirectX/OpenGL apps [https://gpuopen.com/learn/amdpowerxpressrequesthighperformance/; WF]. An AMD community thread reports failures on newer Windows and Hybrid Graphics [WS snippet].
- **Windows Settings > Graphics (per-app GPU preference):** Microsoft support page returned 404; not verified [unverified]. [inference] Offer both: exports in the exe plus a note to set the preference in Settings.
- Both exports must be in the executable itself [AMD page; WF].

---

## 3. In-app UI for tuning and customization

- **Dear ImGui:** MIT; latest v1.93.1 (releases page "26 Nov"; tags page: v1.93.1 Nov 26, 2026, v1.93.1-docking Nov 27, 2026) [https://github.com/ocornut/imgui, /releases, /tags; WF]. Docking and multi-viewport are on the separate **docking branch**, "kept in sync with master regularly" — they are not stated to be in master [same; WF]. Backends in `docs/BACKENDS.md`: `imgui_impl_sdl3.cpp`, `imgui_impl_glfw.cpp`, `imgui_impl_opengl3.cpp` [https://raw.githubusercontent.com/ocornut/imgui/master/docs/BACKENDS.md; WF]. That file names only `example_win32_directx11` as an example directory; `example_sdl3_opengl3` was not verified there [unverified].
- **How it is usually paired:** one SDL3 or GLFW window, a GL context, `ImGui_ImplSDL3_*` + `ImGui_ImplOpenGL3_*` backends, `ImGui::Render()` after the scene each frame [inference from backend names; I did not read the example]. A second-monitor tuning window could be an ImGui viewport (docking branch) or an ordinary second window [inference].
- **vcpkg:** `imgui` 1.93.1 with features including `docking-experimental`, `sdl3-binding`, `glfw-binding`, `opengl3-binding`, `win32-binding`, `dx11-binding`, `vulkan-binding` [https://vcpkg.link/ports/imgui; WF].
- **Alternatives (status as shown on their repos):**
  - Nuklear: MIT / public domain; no release or date shown [https://github.com/Immediate-Mode-UI/Nuklear; WF].
  - microui: page 404, not verified [WF].
  - RmlUi: MIT (HTML/CSS-like retained UI) [https://github.com/mikke89/RmlUi; WF].
  - Slint: choice of Royalty-free, GPLv3 or Commercial licence; "stable 1.x API"; JS/Python bindings Beta [https://github.com/slint-ui/slint; WF].
  - egui: MIT OR Apache-2.0; "in active development" (Rust) [https://github.com/emilk/egui; WF].
- **Not checked:** accessibility/screen-reader support of ImGui, touch support, DPI behaviour [unverified].
- **Gap vs today's in-app menu:** the current app uses Vrui's menu system [context from the brief]; nothing in this section compares the two.

---

## 4. Build and packaging

### 4.1 vcpkg ports (read via vcpkg.link; "Supports" is the port's own field)

| Port | In vcpkg | Version | Windows support field |
|---|---|---|---|
| `realsense2` | yes | 2.59.2 | `!uwp & !(windows & arm)` |
| `libfreenect2` | **not found** (3 × 404: vcpkg.link, vcpkg.io, GitHub ports/ path) | — | — |
| Orbbec SDK (`orbbec-sdk`, `orbbecsdk`) | **not found** | — | — |
| `sdl3` | yes | 3.4.22 | `!uwp` |
| `glfw3` | yes | 3.5.1 | `!android` |
| `imgui` | yes | 1.93.1 | (features above) |
| `glm` | yes | 1.0.3 | all |
| `eigen3` | yes | 5.0.1 | all |
| `nlohmann-json` | yes | 3.12.0 | all |
| `tomlplusplus` | yes | 3.5.1 | `!uwp` |
| `libusb` | yes | 1.0.30 | `!uwp` |
| `opencv` | yes | 4.14.0 | all |

[https://vcpkg.link/ports/NAME for each name; WF]. libfreenect2 absence is "not found on three sources", not a registry-wide proof. libfreenect2's README itself has "vcpkg installation instructions" in a 2020 commit message [https://github.com/OpenKinect/libfreenect2/commits/master; WF], which suggests an older port or overlay existed [inference]; a custom vcpkg overlay port would be needed otherwise.

- **Manifest mode:** `vcpkg.json` in the project; `vcpkg install` with no arguments runs manifest mode; each manifest gets its own `vcpkg_installed`; `builtin-baseline` and `overrides` pin versions [https://learn.microsoft.com/en-us/vcpkg/concepts/manifest-mode; WF, updated 2025-06-27].
- **CMake integration:** set `CMAKE_TOOLCHAIN_FILE` to `<vcpkg-root>/scripts/buildsystems/vcpkg.cmake`; the page recommends CMake Presets with `$env{VCPKG_ROOT}` [https://learn.microsoft.com/en-us/vcpkg/users/buildsystems/cmake-integration; WF, updated 2026-07-01]. CMake docs show presets schema up to version 13 (CMake 4.5); `CMakeUserPresets.json` is for local, uncommitted settings [https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html; WF].

### 4.2 Compilers

- Clang/LLVM (clang-cl) works in Visual Studio 2019 16.2+ and 2022 via the "C++ Clang tools for Windows" component, for MSBuild and CMake [https://learn.microsoft.com/en-us/cpp/build/clang-support-msbuild; WF, updated 2025-12-12]. MinGW: not covered by the pages read [unverified].
- Image used by GitHub runners ships VS 2022 17.14, CMake 3.31.6 and a vcpkg checkout [below]. That matches the MSVC toolchain, which is what vcpkg targets most [inference].

### 4.3 CI: GitHub Actions Windows runners

- Public-repo labels: `windows-latest`, `windows-2025`, `windows-2025-vs2026`, `windows-2022`; ARM64: `windows-11-arm`, `windows-11-vs2026-arm` [https://docs.github.com/en/actions/reference/runners/github-hosted-runners; WF]. Standard runners are free in public repos; private Windows 2-core is $0.010/min [https://docs.github.com/en/billing/managing-billing-for-github-actions/about-billing-for-github-actions; WF].
- `windows-2025` image 20261129.346.1: VS Enterprise 2022 17.14.37906.3, CMake 3.31.6, vcpkg (commit `ba33ef1a2f`, no version), Windows SDK 10.0.26100, LLVM 20.1.8 [https://github.com/actions/runner-images (windows-2025 readme); WF]. `windows-2022` same VS/CMake/vcpkg [windows-2022 readme; WF]. Runners have no GPU and no Kinect, so only build + headless unit tests are possible [inference].

### 4.4 Distribution to a non-technical user

| Option | What the sources say | Note |
|---|---|---|
| Portable zip | no source read | Simplest; SmartScreen warns on unsigned exes [inference] |
| MSIX | Unsigned install needs Windows 11 `Add-AppxPackage -AllowUnsigned` and a special OID; Microsoft: "Don't use this feature to distribute your app widely"; executable content needs admin install [https://learn.microsoft.com/en-us/windows/msix/package/unsigned-package; WF, 2026-04-15]. Store MSIX is free to sign (the Store re-signs) [https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options; WF, 2026-11-10] | Drivers cannot go in MSIX [inference] |
| Inno Setup | latest 7.1.1, Oct 28, 2026; "copyrighted software. There are some restrictions on distribution and use"; commercial users asked to buy a licence [https://jrsoftware.org/isinfo.php; WF] | Licence terms need a read before use |
| WiX Toolset | v7.0.1, Oct 26, 2026, now served at firegiant.com; licence / OSS fee not found on the page [https://www.firegiant.com/wixtoolset/; WF] | [unverified] |

- **Signing costs 2026:**
  - **Azure Artifact Signing** (formerly Trusted Signing): about $9.99/month per the Microsoft code-signing options page [WF]; the Azure pricing page itself showed only "$-" placeholders [https://azure.microsoft.com/en-us/pricing/details/artifact-signing/; WF]. Quotas: Basic 5,000, Premium 100,000 signatures/month. Public preview per the overview [https://learn.microsoft.com/en-us/azure/artifact-signing/overview; WF, 2026-08-03]. Eligible: organizations in USA, Canada, EU, UK; individuals in USA and Canada only [code-signing options; WF]. "does not provide instant SmartScreen trust" [same].
  - **OV certificate** about $150–300/year; **EV** $400+/year; EV's SmartScreen bypass "was removed in 2024" and EV is no longer justified "solely to avoid SmartScreen warnings" [code-signing options; WF].
  - **CA/Browser Forum ballot CSC-31:** code-signing certificate maximum validity 460 days from March 1, 2026 [https://cabforum.org/2025/11/17/ballot-csc-31-maximum-validity-reduction; WF]. Vendors quote 458/459 days (SSL.com, DigiCert) [WS].
  - **SignPath Foundation:** "For OSS projects, our services are free of charge"; verifies the binary came from your open-source repo [https://signpath.org/; WF]. Terms not read [unverified]. This repo is GPL and public on GitHub per earlier README, so it is the cheapest candidate [inference].
  - SmartScreen reputation builds over time for any certificate [code-signing options; WF].
- **Bundling camera drivers:**
  - Kinect v2 under libfreenect2: Zadig is a GUI; no documented silent-install switch found; libwdi's default WinUSB/libusb0/libusbK driver files are already signed from libwdi 1.1.0 [WS]; Windows may later prefer the inbox driver after replug [WS, unverified]. A driver package with its own `.inf` would need Partner Center attestation signing, which needs an EV certificate for the account [https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs; WF, 2026-08-26].
  - Kinect v2 under Microsoft SDK 2.0: runtime is for IT pre-install; others get it from Windows Update on first plug-in; whether an app may bundle the runtime installer is not confirmed [WS of the EULA, unverified].
  - RealSense / Orbbec: no driver replacement documented on the pages read; Orbbec needs the metadata registration script [WF/WS above].

---

## 5. Control and input on Windows

- **Named pipes** replace the FIFO: a client connects with `CreateFile`/`CallNamedPipe` [https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipes; WF, updated 2025-04-15]. Caution: "If the server service is running, all named pipes are accessible remotely. If you intend to use a named pipe locally only, deny access to NT AUTHORITY\NETWORK or switch to local RPC." Default DACL grants "read access to members of the Everyone group and the anonymous account"; use the logon SID in the DACL to block other sessions [https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights; WF]. So "local-only by default" is **not** supported by the docs; a security descriptor is needed [from sources].
  - Whether PowerShell/cmd scripts can write to `\\.\pipe\name` as simply as to a FIFO: `\\.\pipe\` naming and `NamedPipeClientStream` use were not verified [unverified; MEMORY: .NET `NamedPipeClientStream` exists].
- **AF_UNIX sockets:** Windows has had them since Insider build 17063 (Dec 2017 post); only `SOCK_STREAM`; no ancillary data, no autobind, no `socketpair` [https://devblogs.microsoft.com/commandline/af_unix-comes-to-windows/; WF]. Current state not checked.
- **Localhost TCP / HTTP / WebSocket / OSC** (libraries):
  - cpp-httplib: MIT, header-only, lists WebSocket; "officially supports only the latest Visual Studio" [https://github.com/yhirose/cpp-httplib; WF].
  - IXWebSocket: BSD-3-Clause; tested on Windows; maintainer "sadly I don't have too much time to devote to this library anymore" [https://github.com/machinezone/IXWebSocket; WF].
  - civetweb: MIT; Windows, WebSocket client/server [https://github.com/civetweb/civetweb; WF].
  - Boost.Beast: Boost Software License 1.0 [https://www.boost.org/doc/libs/latest/libs/beast/doc/html/index.html; WF].
  - liblo (OSC): LGPL 2.1 or later; Windows/UNIX; use CMake with Visual Studio [https://github.com/radarsat1/liblo; WF]. oscpack: Cycling74 fork, licence name not shown [https://github.com/Cycling74/oscpack; WF].
  - No activity dates shown for any of these [WF].
  - Inference: localhost TCP bound to 127.0.0.1 with a plain text line protocol keeps the existing "script echoes a world name" idea and works from any scripting language; a named pipe is closest to the FIFO but needs the DACL care above.
- **USB arcade encoder (DragonRise, VID 0079 PID 0006):**
  - SDK note: `SDL_GetJoysticks()` lists it as a joystick; the gamepad API "tells you where a button or axis is on the device", while the joystick page says to prefer the gamepad API [https://wiki.libsdl.org/SDL3/CategoryJoystick and CategoryGamepad; WF].
  - Mapping caveat: a Windows SDL mapping line for GUID `03000000790000000600000000000000` exists but is **shared with other devices** (conflicting "G-Shark GS-GP702") because DragonRise-type devices reuse VID/PID [https://discourse.libsdl.org/t/duplicated-conflicting-guids-for-the-dragonrise-pc-twin-shock-controllers/24112; WF]. Raw joystick buttons (not gamepad mappings) avoid that problem [inference].
  - Whether Windows recognises 0079:0006 as an HID game controller out of the box: one search snippet says the built-in HID game controller driver loads automatically, not confirmed for this device [WS]; needs a test on a real Windows machine. `joy.cpl` is the Windows game-controller applet [WS].
  - Hints: `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS` (set before `SDL_Init`) lets a joystick work without window focus; `SDL_HINT_JOYSTICK_RAWINPUT` (default off) is for "better handling XInput-capable devices"; `SDL_HINT_WINDOWS_RAW_KEYBOARD` default 0 [https://wiki.libsdl.org/SDL3/CategoryJoystick, SDL_HINT pages; WF]. Whether the buttons are needed with the window out of focus (projector window focused or not) depends on the final window setup [inference].
- **Global hotkeys:** `RegisterHotKey` — "Defines a system-wide hot key"; with a NULL window, `WM_HOTKEY` goes to the calling thread's message queue; F12 is reserved for the debugger; Windows-key combos are reserved; registration fails if already taken [https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey; WF, updated 2025-07-01]. No SDL3 global-hotkey or keyboard-grab hint was found [unverified].

---

## 6. Cross-platform precedents and licence

### 6.1 Kreylos on Windows

- SARndbox FAQ: the software "run[s] exclusively on UNIX-like operating systems, ideally on Linux"; "does not run from inside a virtual machine"; "Both versions of the Kinect camera have been discontinued by Microsoft" [https://www.cs.ucdavis.edu/~okreylos/ResDev/SARndbox/FAQ.html; WF]. The install guide says the AR Sandbox "needs to be a real computer" (no VM) and that Mac OS X is no longer recommended [https://www.cs.ucdavis.edu/~okreylos/ResDev/SARndbox/SoftwareInstallation.html; WF].
- The upstream GitHub repo does not mention Windows; GPL-2.0; Vrui 4.6 build 005 or newer needed; last upstream commit 2018-12-17 (author date) / 2019-06-17 (committer date) [https://github.com/KeckCAVES/SARndbox; WF + API].
- Vrui/WSL: no statement found on Vrui on Windows or WSL; the doc-ok forum search yielded snippets only [WS]. Per the FAQ's "VM" statement, WSL2 would not be supported [inference].

### 6.2 AR-sandbox projects that run on Windows

| Project | Engine / camera / platform | Licence | Last activity |
|---|---|---|---|
| Magic Sand (thomwolf) [https://github.com/thomwolf/Magic-Sand; WF] | openFrameworks 0.9.3; "a depth detector (like a Kinect)"; Kinect V1 (SDK 1.0) named in install steps; Windows (zip `magic-sand-win32-v1.0.zip`), macOS, Linux | GPL-2.0 label | last commit 2019-09-13; last release "with-Games-v1.5.4.1", 2017 [API; releases page WF] |
| Magic Sand fork (Harrisandwich) [https://github.com/Harrisandwich/Magic-Sand; WF] | "For Windows/Mac OSX compiled versions … go to the release page"; install Kinect drivers | GPL-2.0 | date not shown |
| Trebbit/AR-Sandbox [https://github.com/Trebbit/AR-Sandbox; WF] | Unity 5.4.3, Kinect SDK 1.8, ships `Build_Alpha_01.exe` | licence file exists, name not shown | not shown |
| skycode2018/AR-Sandbox (Gitee) | Unity 2019.1.0f2, Kinect v1 SDK 1.8 or v2 SDK 2.0 | not known | snippet only [WS] |

- Not checked: commercial vendors, Azure Kinect projects, TouchDesigner/Processing projects [unverified].
- **What they chose [inference from the table]:** the Windows-capable sandboxes use a game/creative framework (Unity, openFrameworks) plus the **Microsoft Kinect SDK**, and they are all on Kinect v1/v2-era cameras; none of the ones read use librealsense or Orbbec. None of the ones read is a port of SARndbox.

### 6.3 Licence implications (GPL-2-or-later codebase)

- This repo's source headers: "either version 2 of the License, or (at your option) any later version" [e.g. `RemoteServer.cpp`; local, 2026-12-09], and `COPYING` is in the root. So the code is GPL **2-or-later**; per the GNU list "most software released under GPLv2 allows you to use the terms of later versions of the GPL as well" [https://www.gnu.org/licenses/license-list.html; PW, first WF hit 429]. Header coverage of every file was not checked [unverified]. The upstream GitHub repo label reads "GPL-2.0" [https://github.com/KeckCAVES/SARndbox; WF].
- **Apache-2.0** (librealsense; libfreenect2's second licence option): "compatible with version 3 of the GNU GPL" but "not compatible with GPL version 2" [GNU licence list; PW]; Apache's own page: the FSF "has never considered the Apache License to be compatible with GPL version 2" [https://www.apache.org/licenses/GPL-compatibility.html; WF]. Inference: because this code is GPL-2-or-later, the combined work can be distributed under GPLv3, which covers Apache-2.0 libraries; any GPLv2-**only** file would block that.
- **Compatible with GPL (from the GNU list):** MIT/Expat (imgui, Orbbec SDK, K4A wrapper), Boost (Beast), Modified BSD (IXWebSocket), zlib (SDL, GLFW), LGPL-2.1 (liblo) [GNU licence list; PW].
- **libfreenect2:** dual licence unconfirmed (`APACHE20` and `GPL2` files exist; no licence text read) [unverified].
- **Proprietary Microsoft Kinect SDK 2.0:** GNU FAQ "WindowsRuntimeAndGPL": "You may link your program to these libraries, and distribute the compiled program to others." and "You may not distribute these libraries in compiled DLL form with the program." — that FAQ entry is about the Windows runtime libraries and the system-library exception ("Both versions of the GPL have an exception to their copyleft, commonly called the system library exception") [https://www.gnu.org/licenses/gpl-faq.html; WF]. For a library not covered by the exception, "you need to provide permission to do that" (FAQ GPLIncompatibleLibs) [same]. Whether the Kinect SDK runtime counts as a "system library" and what its EULA allows [unverified — EULA PDF could not be read]. Search snippets say the EULA limits redistribution to "Distributable Code" and excludes licences that require source disclosure; that is a snippet and an unconfirmed reading [WS]. This question needs a lawyer or the EULA text, not this note [inference].
- **Practical shape [inference]:** a plug-in camera backend that loads the vendor DLL at run time and is not shipped with the zip, plus a copyright holder's explicit linking exception for the app, are the usual ways around it; not decided here.

---

## 7. Summary table

Cost = purchase/licence cost visible in the sources, not engineering time. Risk and status are what the sources above show; no recommendation is implied.

| Option | Cost | Risk | Status (as of 2026-12-09) |
|---|---|---|---|
| Kinect v1 + SDK 1.8 / libfreenect | used sensor only | SDK 1.8 lists Windows 7/8/8.1 only; Zadig step | sales ended 2015; libfreenect last commit 2024-01 |
| Kinect v2 + Microsoft SDK 2.0 | used sensor only | SDK page lists Windows 8/8.1; no Win 11 statement; EULA/GPL question open | sensor production ended 2015; SDK page re-dated 2024-07 |
| Kinect v2 + libfreenect2 | used sensor only; libusbK/UsbDk driver swap; needs USB 3.0 Intel/NEC controller | no commits since 2020-03; not in vcpkg; ASMedia controllers fail; licence text unverified | v0.2.1 (2021-08) |
| Azure Kinect DK + K4A SDK | used only | EOL; SDK retired 2024-08; archived repo | end of production 2023-08-17 |
| Orbbec Femto Bolt / Mega | price not shown | admin metadata script; firmware floors; Microsoft recommendation unverified | current; SDK v2.10.6 (2026-09), wrapper v2.0.12 (2026-05) |
| RealSense D400 (+ D555) | price not shown | owner changing (Cognex deal pending); stereo, not ToF | current; librealsense 2.59.2 beta (2026-11-15) |
| Orbbec Gemini 330/Astra 2 (SDK v2) | price not shown | no vcpkg port; legacy OpenNI devices excluded from v2 | current; v2.10.6 |
| One-interface over several cameras | engineering only (not costed) | no off-the-shelf layer (OpenNI2 unmaintained); mixed driver models | not existing |
| SDL3 + OpenGL (compat) | free (zlib) | GLSL 1.20 / `sampler2DRect` on all three vendors unverified; Intel legacy-mode parts | SDL 3.4.22 (2026-12-01) |
| GLFW + OpenGL | free (zlib) | same GL risks; no gamepad mapping DB in the page read | 3.5.1 (2026-07-31) |
| Vulkan | free | rewrite of ~36 shaders to GLSL ≥ 450 + pipeline code [inference] | glslang lists Vulkan 1.0/1.1 targets |
| Direct3D 11/12 | free | HLSL rewrite; Windows-only [inference] | SPIRV-Cross exists |
| wgpu + naga | free | naga GLSL floor 440+; WGSL/SPIR-V are primary; no texture-rectangle [inference] | v31.0.1 (Dec 2026) |
| Dear ImGui (+ SDL3/GLFW backends) | free (MIT) | docking/viewports on a separate branch | v1.93.1 (2026-11-26) |
| vcpkg manifest + CMake presets | free | libfreenect2 and Orbbec SDK need overlay ports / manual `find_package` | docs updated 2026-07 |
| MSVC / clang-cl | free (VS Community terms not checked) | MinGW not covered | runner images carry VS 2022 17.14 |
| Portable zip | free | SmartScreen warning when unsigned [inference] | — |
| MSIX | free (Store) | unsigned install is Windows 11 + special OID; not for wide use; no drivers [partly inference] | docs 2026-04 |
| Inno Setup | licence terms to read | commercial-use clause | 7.1.1 (2026-10-28) |
| WiX | not found | licence / OSS fee unverified | v7.0.1 (2026-10-26) |
| Azure Artifact Signing | about $9.99/month | public preview; individuals only US/Canada | no instant SmartScreen trust |
| OV / EV certificate | $150–300 / $400+ per year | EV no longer bypasses SmartScreen | 460-day max validity since 2026-03-01 |
| SignPath Foundation | free for OSS | terms not read | active |
| GitHub Actions Windows runners | free for public repos | no GPU, no camera | windows-2025: VS 2022 17.14, CMake 3.31.6 |
| Named pipe control channel | free | default DACL: Everyone can read; remote access when server service runs | documented 2025-04 |
| Localhost TCP/HTTP/WebSocket | free (MIT/BSD/Boost libs) | bind address / firewall prompt [inference] | libs active/unknown |
| SDL3 joystick for DragonRise | free | GUID conflicts; out-of-box recognition unverified | needs a real-machine test |
| `RegisterHotKey` | free | F12 reserved; collisions fail | documented |
| Precedent: Magic Sand (openFrameworks) | GPL-2.0 | Kinect v1 era, last commit 2019 | stale |
| Precedent: Unity sandboxes + Kinect SDK | Unity licence not checked | v1/v2-era cameras | stale |
| Linking the proprietary Kinect SDK | EULA unread | GPL system-library exception may not apply | open |
| Apache-2.0 libs with GPL-2-or-later code | free | need GPLv3 combination; any GPLv2-only file blocks | per GNU/Apache pages |

---

## Sources that failed or were incomplete

- Khronos OpenGL wiki (Rectangle_Texture, Core_And_Compatibility_in_Contexts, Compute_Shader, Getting_Started): HTTP 403 (WF), connection refused (www), Cloudflare challenge via `pw-fetch` — not bypassed.
- Microsoft Tech Community "Azure Kinect migration to partner ecosystem" blog: Microsoft login wall (WF and PW).
- Cognex/RealSense press release PDF: binary, text not extracted.
- learn.microsoft.com: OpenGL-on-Windows, UWP full-screen, SmartScreen reputation, Windows graphics-settings support page: 404.
- developer.nvidia.com Optimus PDF: 403 (the GameWorks page was read instead).
- github.com/microsoft/OpenGLOn12, orbbec/OpenNI2, RandyGaul/microui, Orbbec Gemini 2 page, liblo/liblo: 404.
- GNU licence list: first WF 429, `pw-fetch` worked.
- Not read: Kinect SDK 2.0 EULA, Orbbec EULA, libfreenect2 licence text, Intel D400 datasheet, Azure Kinect SDK installer steps, SignPath terms, WiX licence, Inno Setup LICENSE.TXT, bgfx/Diligent.
- Weak evidence (search snippets only): Windows 11 and Kinect v2, Azure Kinect sales end date, AMD/NVIDIA compat-profile status, Windows on ARM GL pack, DragonRise recognition, Zadig behaviour.
- Some URLs for Microsoft blog posts were not recorded by the fetch agent; they are marked in place.
