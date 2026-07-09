# Easter eggs — user-triggerable hidden surprises

Date: 2026-07-08. Brainstorm pool #3, companion to the 39-catalog
(`research-shadertoy-worlds-brainstorm-2026-07-08.md`) and the IQ sweep
(`research-iq-site-sweep-2026-07-08.md`). Reference as **EGG-n**.

> **Curation decision (2026-07-08):** EGG-6, 7, 9, 10, 11, 16, 17 deleted;
> EGG-19–22 archived (bottom of doc). IDs are stable — gaps are intentional,
> do not renumber. **Active set: EGG-1–5, 8, 12–15, 18.**
> EGG-1–5 are being planned: see
> `docs/superpowers/plans/2026-07-08-easter-eggs-first-five.md`.

## Architecture insight (read first)

The system already senses almost everything an egg needs:
- **Gestures:** FistBumpDetector → shockwave events; HandTracker/HandExtractor →
  hand positions/dwell over the sand.
- **Terrain & water state:** the CPU already does throttled
  bathymetry/water-depth readbacks (physarum basin detection is the precedent),
  so low-Hz shape/flow predicates are proven-cheap.
- **Payoffs:** nearly every reward is an EXISTING control-pipe command
  (`waveBurst`, `colorMap`, `colorCycle`, `crustBand`, `spawnWhale`,
  `spawnKraken`, `rdSeed`, `physarum on`, `worldLabel`, `sculptAt`…) or one of
  the ~69 cataloged visual layers.

So the one real build is a **TriggerWatcher**: a low-Hz (1-2 Hz) module scanning
the filtered elevation grid + water readbacks + hand/gesture events, evaluating
small predicates, and firing egg scripts through the existing pipe. Each egg is
then a predicate + a payoff script. Rules: every egg auto-expires; no egg ever
adds water (product rule); eggs re-arm after a cooldown so they stay magical.

Feasibility: 5 = pure script (ship today) · 4 = small tweak to existing C++ ·
3 = needs the shared TriggerWatcher · 2 = new detector logic beyond it.
★ = favorites.

---

## A. Sculpting rituals (shape-based triggers)

**EGG-1. Volcano Ritual ★** — f3, payoff mostly script
TRIGGER: sculpt a cone with a summit crater (ring + center dip predicate).
PAYOFF: the crater ignites — ember flash (`colorMap` swap + `crustBand` at
crater elevation), a `waveBurst` shockwave, 30 s of lava palette, then it
"goes dormant." Dig the crater deeper and it re-erupts stronger.

**EGG-2. Twin Peaks Lightning** — f3 + IQ-15 layer
TRIGGER: two peaks of similar height within a set distance.
PAYOFF: a crackling plasma/interference arc flickers between the summits
(interference-ripple layer seeded at both peaks); occasional thunder-flash tint.

**EGG-3. Atoll Bloom** — f3
TRIGGER: a closed ring of sand holding user-poured water (lagoon detected:
enclosed wet cells surrounded by dry ring).
PAYOFF: bioluminescent sparkles (`crustBand` + rd seeds) orbit the lagoon rim;
`worldLabel "Atoll discovered"`.

**EGG-4. The Great Flattening ★** — f3 + IQ-14 layer
TRIGGER: the whole box leveled near-flat (elevation variance below epsilon).
PAYOFF: zen reward — a kaleidoscope mandala blooms slowly from the center and
breathes; the first touch dissolves it outward from the fingertip.

**EGG-5. Deepest Dig** — f3, payoff = catalog #37 + script
TRIGGER: any cell dug below a secret depth threshold.
PAYOFF: a portal vortex opens in the pit; hold it open 10 s and a kraken
tentacle-shadow slides past underneath (`spawnKraken` cameo, then despawn).

*(EGG-6, EGG-7 deleted 2026-07-08.)*

## B. Gesture combos (existing detectors)

**EGG-8. Double-Bump Quake ★** — f4
TRIGGER: two fistbumps within ~1.5 s.
PAYOFF: "reality quake" — the warp-ripple (catalog #3) at triple amplitude plus
comet trails (IQ-30) on both rings; brief screen-wide rumble tint.

*(EGG-9, EGG-10, EGG-11 deleted 2026-07-08.)*

## C. Water behavior (reacts to what the USER poured — never adds any)

**EGG-12. Rainbow Falls ★** — f3 + IQ-18 stripe
TRIGGER: sustained fast flow (momentum magnitude) down a steep slope.
PAYOFF: an arcing rainbow band shimmers across the waterfall with a fine mist
dither; fades as the flow dies.

**EGG-13. Maelstrom** — f3 + IQ-28 layer
TRIGGER: a large pool drains quickly through a user-cut channel.
PAYOFF: a whirlpool LUT skin spins up over the drain point, winding down as the
pool empties.

**EGG-14. Flood Myth** — f3
TRIGGER: user floods more than ~2/3 of the box.
PAYOFF: `spawnWhale` breach with an exaggerated wake; `worldLabel` whispers
"…the deluge…"; the whale stays while the sea does.

**EGG-15. Perfect Island** — f3
TRIGGER: exactly one landmass fully surrounded by water.
PAYOFF: circling gull-shadows (abyss overlay sprite slots) + castaway palette;
add a second island and they fly off.

## D. Sequence & clock eggs (pure script — ship today)

*(EGG-16, EGG-17 deleted 2026-07-08.)*

**EGG-18. Calendar Ghosts** — f5
TRIGGER: date-keyed (holidays, the sandbox's "birthday").
PAYOFF: themed palette + label for the day (snow day, ember night, etc.).

## Archived (2026-07-08) — parked, not deleted

**EGG-19. Dream State** — f3 (idle = frame-diff below epsilon)
TRIGGER: sandbox untouched for 10 minutes.
PAYOFF: the world "falls asleep" — valley fog (IQ-16) rolls in, palette breathes
slowly; the first touch wakes it with a gentle ripple from the touch point.

**EGG-20. Ghost Gardener** — f4 (idle + existing physarum)
TRIGGER: untouched for 20+ minutes.
PAYOFF: a physarum network quietly grows across the terrain overnight and
retracts within seconds when someone returns — visitors only ever glimpse it.

**EGG-21. Whale Song Answer** — f4
TRIGGER: dig a deep trench near the living whale.
PAYOFF: the whale dives through the new trench, biolum wake at full brightness —
it "thanks" the digger.

**EGG-22. Kraken Bargain** — f4
TRIGGER: push a sand pile into deep water near the kraken (local depth delta).
PAYOFF: an appreciative ink bloom (catalog #9 warp), and it spares the fish for
a minute (`creatureParam` behavior flag).

---

## Build order (updated after curation)

1. **TriggerWatcher module + EGG-1–5** — the active build; full plan in
   `docs/superpowers/plans/2026-07-08-easter-eggs-first-five.md`.
2. **EGG-8** (double-bump) rides the existing fistbump detector afterward.
3. **Water eggs (EGG-12–15)** reuse TriggerWatcher's water readbacks.
4. **EGG-18** (calendar) is script-only, anytime.
5. Archived eggs (19–22) revisit later if wanted.

Design principles: discoverable by natural play (no manual); auto-expire +
cooldown; never add water; every payoff routes through the control pipe so eggs
stay scriptable/curatable like worlds.
