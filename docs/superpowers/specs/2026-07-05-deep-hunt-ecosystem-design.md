# Deep Hunt — Blue Whale + Squid-School Ecosystem

**Date:** 2026-07-05
**Status:** Approved (brainstorm), ready for implementation planning
**Build:** `~/src/arsandbox-5.1`, branch `feat/fistbump-energy-wave`

## Goal

Turn the existing whale-vs-kraken "abyss game" into a living depth-driven
ecosystem: one blue whale that patrols the shallows and periodically dives to
hunt, plus a school of squids that live in the deepest water and scale with how
much deep water the crowd has sculpted. Creature actions couple back into the
reaction-diffusion (RD) layer via shockwaves.

## Background — what already exists (evolve, don't rebuild)

`AbyssGame.{h,cpp}` (CPU logic), `NavField.{h,cpp}` (Dijkstra gradient nav),
`SurfaceAddAbyss.fs` (SDF creature rendering) already provide:
- A flat `Creature` array (`species` 0=whale, 1=kraken), `maxCreatures=6`.
- Whale states WANDER/DESCEND/DIG_HINT/ENGAGE/FIGHT/RESPAWN; kraken states
  LURK/REVEALED/FIGHT/RESPAWN.
- `findShallowSpawn` / `findDeepSpawn`, `setTerrainHint(elevations,w,h)`.
- `setCounts(numWhales,numKrakens)`, `spawnWhale`/`spawnKraken`, `reset`.
- `pollSonarPing(x,y)` → already forwarded to `waveBurst` (a shockwave) on a
  fight strike. **This is the hook for the RD wipe.**

**We reskin the kraken as the squid** (species 1), keep the flat array + nav +
SDF pipeline, and retune behavior + population + rendering.

## Locked requirements (user)

1. **1 blue whale + multiple squids** (max 5 squids; `maxCreatures` stays 6).
2. **Whale:** patrols near-surface elevations, **always in water**; every
   **2–3 minutes** dives to hunt the **nearest** squid; **always wins**;
   **returns to the shallows** after.
3. **Squids:** dwell in the **deepest water**; **population scales with
   available deep water**; **do not appear if no water is deep enough**;
   **respawn every few minutes**; **longer tentacles** (more realistic).
4. **Shockwave wipes the RD pattern**, which then **reforms naturally**.

## Approved behavioral conditions

- **W1 — Telegraph the dive:** brief surface spout/sound before descending.
- **W2 — Target = nearest squid** (locked).
- **W3 — Barrier defeats the hunt:** if the crowd walls the deep off from the
  whale's water, it can't reach the squid — paces the barrier, aborts, retries
  next cycle (reuses the NavField reachability/channel mechanic).
- **W4 — Victory spout** on return to the shallows (reuses the victory-lap).
- **S1 — Population scales with deep water** (locked): more/deeper basins ⇒ more
  squids up to the max; fill the deep ⇒ they thin out.
- **S2 — Escape:** RESOLVED → whale **always catches** its target. Escape is a
  config knob `huntEscapeChance` defaulting to **0.0** (code path exists, off).
- **S3 — Ink puff** when caught (brief dark cloud) + faint **bioluminescent
  glow** in the deep.
- **E1 — Steady state:** hunt rate ≈ respawn rate ⇒ stable population (emergent).
- **E2 — Terrain drives life:** fill the deep ⇒ squids fade out, whale reverts
  to pure surface patrol; re-dig ⇒ they return (emergent from S1).
- **R1 — The catch emits the shockwave** that wipes RD around the strike; RD
  reforms via auto-seed/growth.
- **R2 — Crowd `waveBurst`/fistbump also wipes RD** by hand.
- **R3 — RD regrows faster over water** than dry high ground (optional/stretch).

## Technical design

### Population + depth gating (`AbyssGame`)
- Fixed 1 whale. Squid target count derived each terrain update from a
  **deep-water metric** off `terrainHint` + nav navigability:
  `deepCells` = navigable cells with elevation below `squidDepthThreshold`
  (cm below sea level). `targetSquids = clamp(floor(deepCells / cellsPerSquid),
  0, maxSquids)`. If the deepest navigable cell is shallower than
  `squidDepthThreshold` ⇒ `targetSquids = 0` (none appear).
- Reconcile live: spawn/despawn squids toward `targetSquids` (graceful fade via
  glow ramp), never exceeding `maxCreatures-1`.

### Whale hunt loop (state machine, retuned)
`WANDER` (surface patrol: bias toward shallow **but wet** cells; never leave
water) → every `huntInterval` (2–3 min, randomized) pick the **nearest** squid,
enter `W1 telegraph` (surface spout, ~1.5 s) → `DESCEND` toward the squid via
NavField gradient (squids are the nav sources) → `ENGAGE`/`FIGHT` (brief; whale
wins unless `huntEscapeChance` fires) → **catch**: emit sonar ping/shockwave +
squid ink+despawn → `ASCEND`/return to shallows (`W4 victory spout`) → `WANDER`.
- **W3:** if the target squid is unreachable (NavField distance = ∞ / walled
  off), abort the descent, pace the boundary, reschedule the hunt.
- Whale never leaves water: clamp WANDER to wet navigable cells; if shallows
  dry, seek nearest remaining water.

### Squid behavior (deep-dwellers)
- Idle: drift/pulse near the deepest cells; stay below the shallow line.
- On caught: `S3` ink puff (brief dark disc in the shader) + fade out; start
  `respawnTimer` (~2–3 min). Respawn only if deep water still exists (S1/E2).
- Optional: scatter up-slope when the whale is within N cells (kept simple; no
  escape by default).

### Rendering (`SurfaceAddAbyss.fs`)
- **Blue whale:** large, slow, blue-toned SDF body; surface spout when
  telegraphing/victory.
- **Squid:** SDF with **longer tentacles** (extend the tentacle length/segment
  count constants), pulsing mantle, faint bioluminescent glow, ink puff disc.

### RD coupling (`ReactionField` + shockwave)
- Add `ReactionField::wipe(cx,cy,radius)` — a pass that resets the field
  (U=1,V=0) inside a disc (or a scissored square approximation for v1) in nav/
  sim-grid space. Auto-seed + growth then reforms the pattern naturally.
- **R1:** the whale's catch already produces a sonar ping → shockwave; also call
  `reactionField->wipe(pingX,pingY, wipeRadius)`.
- **R2:** the `waveBurst`/fistbump shockwave path calls the same wipe.

### Config / control pipe
- Reuse the `abyss*` cfg block; add: `squidDepthThreshold` (cm), `cellsPerSquid`,
  `maxSquids`, `huntIntervalMin/Max` (s), `squidRespawnMin/Max` (s),
  `huntEscapeChance` (0), `rdWipeRadius`.
- Pipe: keep `abyss on|off`/`abyssReset`; `spawnKraken`→`spawnSquid` alias.

## Tuning defaults (start here, tune live on synth)
- `huntInterval` 120–180 s · `squidRespawn` 120–180 s · `squidDepthThreshold`
  −12 cm · `cellsPerSquid` sized for ~1 squid per moderate basin · `maxSquids` 5
  · `rdWipeRadius` ≈ the shockwave ring radius · `huntEscapeChance` 0.

## Build sequence
1. **Population + depth gating** in `AbyssGame` (deep-water metric, squid target
   count, reconcile, `setCounts` for 1 whale + N squids).
2. **Whale hunt state machine** retune (periodic nearest-squid hunt, telegraph,
   always-catch, return-to-shallows, W3 unreachable-abort).
3. **Squid behavior** (deep dwell, caught→ink→despawn→respawn-if-deep).
4. **Rendering** in `SurfaceAddAbyss.fs` (blue whale, long-tentacle squid, ink,
   glow, spout).
5. **RD coupling** (`ReactionField::wipe` + wire catch-shockwave and waveBurst).
6. **Config + pipe knobs**, then **build + synth validation**.

## Validation (no hardware)
Synth ramp already has a deep basin (right third, down to −30 cm). Run the
looping synth demo; confirm: squids appear only in the deep third and scale when
the basin is enlarged; whale patrols the shallows and dives ~every 2–3 min to
the nearest squid, catches it, returns; the catch shockwave wipes RD locally and
it regrows; filling the deep removes squids.

## Out of scope / stretch
- R3 (water-biased RD regrowth) — optional.
- True disc-wipe shader (v1 may approximate with a scissored square).
- Squid escape behavior (code path present, disabled by default).
