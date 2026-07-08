# Ideas index — brainstorm corpus (2026-07-08)

One-page map of the visual/feature idea pool. ~91 scored ideas across three
documents, each with its own ID scheme so any idea can be referenced
unambiguously in specs, commits, and conversation.

| Doc | IDs | Count | What's inside |
|---|---|---|---|
| [research-shadertoy-worlds-brainstorm-2026-07-08.md](research-shadertoy-worlds-brainstorm-2026-07-08.md) | **#1–#39** | 39 | Six Shadertoy/iq techniques (domain warp, LIC flow-comb, hex SDF, squircles, orbit traps) applied to worlds: material skins, flow visualization, transitions, interaction ripples. Shortlist in its §5. |
| [research-iq-site-sweep-2026-07-08.md](research-iq-site-sweep-2026-07-08.md) | **IQ-1–IQ-30** | 30 | Full 145-article iquilezles.org sweep: lighting/AO/shadows, voronoi & terracing worlds, cosine-palette engine, dither/quality fixes, games (gravity marbles, Life colonies), post-warp transitions. Combo packs in §G, shortlist in §H. |
| [research-easter-eggs-2026-07-08.md](research-easter-eggs-2026-07-08.md) | **EGG-1–EGG-22** | 11 active | User-triggerable hidden surprises. Curated 2026-07-08: active = EGG-1–5, 8, 12–15, 18; deleted = 6, 7, 9–11, 16, 17; archived = 19–22. Central enabler: the TriggerWatcher module. EGG-1–5 in implementation planning. |

## Cross-cutting facts (verified this session)

- Feasibility scale used everywhere: 5 = script/colormap · 4 = small shader/C++
  edit · 3 = new SurfaceAdd layer or TriggerWatcher predicate · 2 = new field
  sim/detector · 1 = research.
- Verified capability map (pipeline, samplers, knobs, extension checklists):
  `.ultra/worlds-shadertoy/t1.out`; full iq technique inventory (145 articles):
  `.ultra/iq-sweep/t1-t4.out`.
- Shared plumbing that unlocks many ideas at once: warp-amplitude uniform
  (#3/#36/#37, IQ-28/29), LIC layer (#11–#16), hex helper (#24–#28),
  TriggerWatcher (most EGGs), lighting foundation pack (IQ-27→2→1→3→25).
- Product rule respected throughout: nothing ever adds water automatically.
- Known false alarm: `bin/neon.sh` lowercase `colormap` is NOT a bug
  (`isToken` is case-insensitive, `Sandbox.cpp:1830`).
- iq shader sources are CC BY-NC-SA 3.0 — attribute on near-verbatim ports.

## Current status

Eggs curated (2026-07-08): active set EGG-1–5, 8, 12–15, 18. **EGG-1–5 +
TriggerWatcher are the first build** — implementation plan:
`docs/superpowers/plans/2026-07-08-easter-eggs-first-five.md`. Worlds/IQ pools
(#1–39, IQ-1–30) still await narrowing.
