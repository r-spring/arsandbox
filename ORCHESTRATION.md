# Orchestration: Windows-portable rewrite plan (card b181df)

Question from Robert: if we did a full rewrite so someone can run this simply on Windows, with the same
performance and more options to customize and optimize it, how would we do it?

Deliverable: a written plan, `docs/rewrite/WINDOWS-REWRITE-PLAN.md`, plus the two evidence files it rests on and
one independent review. No source, build or config changes in this run.

Already known (not redone here):
- Card 91548b (Robert's own, separate run) answered "Rust?": a port is a rewrite, the hot work is on the GPU,
  low value. This plan uses that as input and does not repeat it.
- Card 600794 (separate run) is a performance and line-count review of the current C++. Not touched.
- Current stack: ~28k lines C++, Vrui 14.1 (app loop, tools, GLMotif UI, config, CommandDispatcher FIFO),
  Kinect 5.1 package (Kinect v2 on the rig), 36 legacy GLSL 1.20 shaders on texture rectangles, Linux-only
  scripts (`bin/*.sh`, arcade daemon on `/dev/input/js0`). Measured water sim: 3.2 ms median per frame (KB §4h).

## Steps

1. Dependency and surface inventory (card 6616fb, claude sonnet high). Files: `docs/rewrite/01-inventory.md` only.
    - after: none
    - Content: every Vrui/GLMotif/Misc/Geometry/Math/IO/Threads/Comm/Kinect/Images/Video/Realtime/sys use, by
      subsystem, with file:line examples and counts; every runtime surface that must survive (pipe commands, CLI
      flags, cfg keys, key bindings, file formats: BoxLayout.txt, ProjectorMatrix.dat, .cpt, worlds.catalog,
      Kinect per-serial calibration, stream files); Linux-only code; GL/GLSL feature use per shader; perf
      numbers already measured.
    - Evidence: the file exists, each claim has a file:line or command, counts reproduce with the grep shown.
2. Windows platform landscape, late 2026 (card 1c561b, claude sonnet high; web fetches through Haiku subagents).
   Files: `docs/rewrite/02-windows-landscape.md` only.
    - after: none
    - Content: depth cameras on Windows (Kinect v1, v2, Azure Kinect and Orbbec Femto, RealSense, Orbbec Gemini):
      SDK, licence, maintenance state, driver install steps, factory intrinsics; window/GL options (SDL3, GLFW,
      OpenGL 4.x core on Intel/AMD/NVIDIA Windows drivers, Vulkan/wgpu as alternatives); tuning UI (Dear ImGui);
      build and packaging (CMake + vcpkg, MSVC, portable zip vs installer, SmartScreen); projector on a second
      display, DPI, vsync, hybrid-GPU selection; arcade encoder input; control channel replacing the FIFO.
    - Evidence: every claim has a URL and the date read, and the fetch route used.
3. Synthesis: the rewrite plan (root b181df, after 1 and 2). Files: `docs/rewrite/WINDOWS-REWRITE-PLAN.md`.
    - Content: recommended stack and rejected alternatives with reasons; module map old → new; how
      customization works (data-driven worlds, effect plug-ins, quality presets, live tuning UI, shader hot
      reload); optimization options; parity gates for "same performance" (baseline from the Linux build on the
      synthetic stream); phased migration so the exhibit keeps running; effort and risks; licence (GPL-2+).
4. Independent review (card 416690, claude opus high, after 3). Files: `docs/rewrite/03-review.md` only.
    - Content: wrong or unsupported claims, missing subsystems, risks the plan underrates, checked against the
      code and the two evidence files.
    - Evidence: each finding cites the plan section and the code or source that contradicts it.
5. Revise the plan from the review, then `finish self` (root b181df).

## Card record

| Step | Card | Model | State | Outcome |
|---|---|---|---|---|
| 1 | 6616fb | claude sonnet high | done | 01-inventory.md, integrated 4c39e21 |
| 2 | 1c561b | claude sonnet high | done | 02-windows-landscape.md, integrated 5ac463b |
| 4 | 416690 | claude opus high | done | 03-review.md, integrated 0147d81; all 12 findings taken into the plan |

## Limits

Caps: 3 open, 6 total, depth 1. Policy: write only under `docs/rewrite/` (and this file); no source, build,
config or script changes; no installs; no push, merge or PR; never run SARndbox on the live display `:0`.

## Outcome

- Step 3: `docs/rewrite/WINDOWS-REWRITE-PLAN.md` first version 9ca0dde; revised after the review (step 5).
- Step 5: plan revised; its last table maps each of the 12 review findings to the section that takes it up.
- Main change from the review: the rig camera is a Kinect v1 per commit 085d0b4 (checked by b181df with
  `git show 085d0b4`), so the first camera backend is Kinect v1 via libfreenect reading Kreylos's intrinsics file.
