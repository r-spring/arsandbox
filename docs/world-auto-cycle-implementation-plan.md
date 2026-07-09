# World Auto-Cycle Implementation Plan

## Summary

Implement an automatic world rotation system for the AR sandbox:

- Every 5 minutes, switch to the next world in the active world list.
- A switch must behave like a controlled restart: clear transient effects, reset water, reset/seed reaction diffusion, invert the Gray-Scott reaction values, and apply a fresh world profile.
- Keep at least 10 active worlds. Use the existing archive/catalog material as inspiration, especially the reef, abyss, hydrothermal, volcanic, neon, arctic, toxic, inverted, and lava worlds.
- Give every world at least 5 distinct terrain palette colors.
- Make the water visibly different from world to world through color, reflection, speed, roughness, attenuation, absorption, evaporation, rain, and optional wave bursts.
- Give each world reaction colors complementary to that world's terrain/water palette.
- Increase default squid speed by 1.5x.
- Keep color cycling bounded: it may start quickly, then slowly decays to a complete stop over 30 seconds and leaves the palette frozen at its final rotated colors.

This plan is written so a junior developer or another agent can implement it directly.

## Behavioral Contract

### World switching

- Add a runtime auto-cycle timer in `Sandbox`.
- Default interval: `300.0` seconds.
- Default enabled state: on.
- When the timer elapses, execute the configured next-world script exactly like the current manual next-world event does.
- Manual next/previous world events must reset the auto-cycle timer so a manual switch is not immediately followed by an automatic switch.
- The script that applies the new world must begin with a reset command, then apply the world's palette, water, reaction, and feature settings.

### Controlled restart on each world

Each world script must call a new control-pipe command first:

```text
worldReset
```

`worldReset` must:

- Clear shockwaves.
- Disable and reset reaction diffusion.
- Disable and reset crust.
- Disable and clear physarum.
- Disable and reset abyss creatures.
- Request a water clear.
- Reset any transient sculpting state if present.
- Leave the program running; do not relaunch the process.

Then the world script must apply its profile:

- Terrain `colorMap`.
- `worldLabel`.
- Water values.
- Feature toggles.
- Reaction values and colors.
- Reaction random seeding.
- Color cycling start speed and 30-second decay.

### Reaction diffusion

Add these control-pipe commands:

```text
rdRegime invert
rdRegime custom f0 k0 f1 k1 f2 k2
rdRestart <count> <radius>
rdColor <bodyR> <bodyG> <bodyB> <rimR> <rimG> <rimB> <accentR> <accentG> <accentB>
```

Required behavior:

- `rdRegime invert` swaps the current Gray-Scott feed/kill values for each terrain band.
- `rdRegime custom ...` sets explicit feed/kill pairs for the three terrain bands.
- `rdRestart` clears the reaction texture and queues `<count>` random seeds with `<radius>`.
- `rdColor` sets runtime reaction colors used by the surface shader.
- Reaction reset and seed stamping must work even if reaction diffusion was disabled immediately before the reset.

Implementation detail:

- `ReactionField::runSteps()` currently returns early when disabled. Move pending reset and pending seed stamping before the enabled check, or add a helper that applies pending reset/seeds before returning. This prevents stale patterns from surviving a world switch.
- Keep the existing 16-slot seed ring in mind. If a world asks for more than 16 seeds, loop in the command handler across frames or clamp to 16 and document that cap. Recommended v1: clamp to 16 and use world scripts with 6 to 12 seeds.

### Reaction colors

Replace the hard-coded reaction display palette in `SurfaceAddReaction.fs` with uniforms:

```glsl
uniform vec3 reactionBodyColor;
uniform vec3 reactionRimColor;
uniform vec3 reactionAccentColor;
```

Use all three uniforms in the shader so the compiler does not optimize any away. The fragment shader should still use the reaction texture's chemical values to choose intensity, edge/rim, and accent behavior, but the hues must come from these uniforms.

Wire the uniforms through `SurfaceRenderer`:

- Add default reaction colors in the constructor.
- Add `setReactionColors(body, rim, accent)` or equivalent.
- Register the new uniforms directly after `reactionSampler`.
- Upload them in the exact same order as registration.
- Increase `shader.setNumUniforms(36)` to account for the new uniforms. The expected value is `39` if adding exactly three `vec3` uniforms and no other uniforms.

Important mistake to avoid:

- `GLShader` relies on ordered uniform registration and upload. Do not insert the locations in one order and upload in another.

### Color cycling

Current color cycling uses speed as `speed / 100` revolutions per second. Add controlled decay:

```text
colorCycle <speed> <decaySeconds>
```

Keep backward compatibility:

- `colorCycle 0` disables cycling and restores the original color map.
- `colorCycle 1` still works as the old on/off style command.
- `colorCycle <speed>` starts cycling at that speed without decay, matching old behavior.
- `colorCycle <speed> <decaySeconds>` starts cycling at `<speed>`, linearly decays to zero over `<decaySeconds>`, then freezes the palette at the final rotated colors.

Recommended defaults:

- Clamp speed to `0.0` through `30.0`.
- Use `30.0` seconds decay in every world script.
- Use start speeds from `8.0` to `18.0` depending on world energy. Avoid using the old event cap of `60` for scripted cycling.

Implementation detail:

- Add separate state for "cycle has an original color backup" and "cycle is currently moving".
- Do not call `setColorCycling(false)` when decay reaches zero, because that restores the original colors. Instead, stop updating the phase and leave the current rotated palette frozen.
- Add a method such as `setColorCyclingDecay(float speed, float now, float duration)` on `ElevationColorMap`, or keep the timing in `Sandbox` and call an explicit update method. Prefer keeping color-map phase math inside `ElevationColorMap`.

### Water reset and per-world water differences

Add a water-clear request API to `WaterTable2` rather than relying on `setWaterLevel`.

Recommended design:

- Add `unsigned int clearVersion` to `WaterTable2`.
- Add `unsigned int appliedClearVersion` to each GL `DataItem`.
- Add `requestClearWater()`.
- Add `applyPendingClear(GLContextData&) const`.
- At the start of water simulation/render usage, clear all quantity textures for a context whose applied version is stale.

Clear behavior:

- Clear all three quantity framebuffer attachments.
- Clear value should be `(domain.min[2], 0, 0, 0)`.
- Reset `quantity.current` to `0`.
- Save and restore framebuffer binding, draw buffer, viewport, and clear color if the implementation changes those GL states.

Reason:

- A single `Sandbox` boolean clear flag is not enough if there are multiple GL contexts. Versioning makes the reset apply once per context.

Each world script must set at least these water fields:

```text
waterColor r g b
waterReflectionColor r g b
waterSpeed value
waterAttenuation value
waterRoughness value
waterAbsorption value
evaporationRate value
rainStrength value
```

Use `waveBurst` only as an accent for high-energy worlds. Do not use `addWater` as part of a world reset; it fights the requested restart behavior.

### Squid speed

In `AbyssGame.cpp`, increase squid default speeds by 1.5x:

- `KRAKEN_SPEED_DRIFT`: `0.5f` to `0.75f`.
- `KRAKEN_WORM_AVOID_SPEED`: `1.1f` to `1.65f`.
- Leave chase pulse formulas derived from drift, so they scale automatically.
- Do not change whale speed constants unless a separate request asks for it.

## Implementation Steps

### 1. Add configuration knobs

Add these config lookups in `Sandbox` construction:

```text
worldAutoCycle = true
worldCycleIntervalSec = 300.0
worldColorCycleMaxSpeed = 30.0
worldColorCycleDecaySec = 30.0
```

Add `Sandbox` members:

```cpp
bool worldAutoCycle;
double worldCycleIntervalSec;
double lastWorldCycleTime;
bool worldCycleClockInitialized;
float worldColorCycleMaxSpeed;
float worldColorCycleDecaySec;
```

Behavior:

- Initialize `lastWorldCycleTime` on the first `frame()` call using application time.
- On every `frame()`, if enabled and elapsed time is at least the interval, run `worldNextCommand` asynchronously and reset `lastWorldCycleTime`.
- Reuse the same helper for manual next/previous world commands so the timer reset is consistent.

Suggested helper names:

```cpp
void runWorldCommand(const std::string& command);
void runNextWorldCommand();
void runPreviousWorldCommand();
void resetWorldCycleClock(double now);
```

### 2. Add world reset command handling

In the control-pipe parser in `Sandbox.cpp`, add:

```text
worldReset
waterClear
rdRegime
rdRestart
rdColor
```

`worldReset` should call the same lower-level helpers as the individual reset commands. Keep it idempotent so scripts can safely call it every time.

For renderers:

- When disabling abyss, also call renderer setters so the surface shader stops drawing stale creatures.
- When setting reaction colors, update every `SurfaceRenderer` in `renderSettings`.

Validation:

- Clamp numeric values for new commands.
- If parsing fails, ignore the command and print a concise warning.

### 3. Make reaction reset reliable

Update `ReactionField`:

- Add accessors for current regime if needed by `rdRegime invert`.
- Add `invertRegimes()` or implement inversion in `Sandbox` using existing getters/setters.
- Apply pending reset and seed stamping before the enabled early return.
- Keep `rdClear` as a pure clear command and let `rdRestart` call clear plus random seed queueing.

Recommended inversion:

```cpp
newFeed[i] = oldKill[i];
newKill[i] = oldFeed[i];
```

Then clamp:

```text
feed: 0.0000 to 0.1400
kill: 0.0000 to 0.1300
```

This satisfies the requested "invert the GS values" literally while keeping values in a sane Gray-Scott range.

### 4. Add reaction color uniforms

Update the reaction overlay shader and renderer plumbing:

- Replace hard-coded cosine palette constants in `SurfaceAddReaction.fs`.
- Add the three `vec3` uniforms.
- Add matching members and setters in `SurfaceRenderer`.
- Register and upload uniforms in lockstep.
- Raise the uniform count from `36` to `39`.

Acceptance check:

- Start the app, switch between at least two worlds with visibly different reaction colors, and verify the shader still links.

### 5. Add decaying color cycle

Update `ElevationColorMap`:

- Preserve old command behavior.
- Add state for decay start time, duration, start speed, and accumulated phase.
- During decay, linearly reduce speed to zero over the configured duration.
- At zero, stop motion and keep final colors.
- Only restore original colors when the user/script explicitly sends `colorCycle 0`.

Update control parsing:

- Parse optional second argument.
- Clamp speed to configured max.
- Default decay to `worldColorCycleDecaySec` when world scripts call the two-argument form.

### 6. Add robust water clearing

Update `WaterTable2`:

- Implement the versioned clear request described above.
- Call `applyPendingClear` before any water quantity texture is used for simulation/rendering.
- Ensure all context-specific quantity textures are cleared.

Acceptance check:

- Add water, trigger `waterClear`, and verify the rendered water disappears without requiring app restart.
- Trigger a world switch and verify the new world starts from a dry water state unless its script explicitly adds rain.

### 7. Make world scripts portable and profile-driven

Fix path assumptions:

- Replace hard-coded `~/src/arsandbox-5.1/...` paths in world scripts/catalog handling with paths relative to the script directory.
- `bin/next-world.sh` and `bin/previous-world.sh` should resolve repo root from `dirname "$0"` and read `etc/worlds.list` from that root.
- Avoid commands that break because the current workspace path contains spaces.

Recommended structure:

- Add `bin/world-lib.sh` with reusable helpers:
  - locate repo root
  - locate control pipe
  - send one command
  - send reset
  - apply water profile
  - apply reaction profile
- Each world script sources `world-lib.sh`, calls `world_reset`, then sends its profile commands.

### 8. Curate at least 10 worlds

Use all 13 existing playlist worlds unless a script is missing:

```text
default
coral-lagoon
kelp-forest
twilight-zone
bioluminescence
hydrothermal-vents
abyss
neon
arctic-crystal
alien-toxic
volcanic-inferno
inverted-neon
lava-world
```

Ensure every active world:

- Has a script in `bin/`.
- Has a palette file with at least 5 distinct colors.
- Calls `worldReset` first.
- Sets water values.
- Sets reaction colors.
- Sets reaction regime and seed behavior.
- Chooses the intended feature focus.

Feature focus assignments:

| World | Primary features |
| --- | --- |
| `default` | calm baseline, reaction low, no crust |
| `coral-lagoon` | reaction bloom, gentle water, light physarum optional |
| `kelp-forest` | physarum/mold, green reaction complement |
| `twilight-zone` | abyss ambience, slow reaction |
| `bioluminescence` | reaction + abyss glow |
| `hydrothermal-vents` | crust + reaction, hot shimmer water |
| `abyss` | abyss creatures, low water visibility |
| `neon` | fast reaction colors, color cycle high start |
| `arctic-crystal` | crust, slow cold water |
| `alien-toxic` | reaction diffusion, acid water |
| `volcanic-inferno` | lava eruption, crust, wave burst |
| `inverted-neon` | inverted GS showcase, strong complementary reaction |
| `lava-world` | lava eruption + crust, fastest water/rain accent |

Palette requirement:

- Existing palettes already appear to meet the 5-color minimum. Still add validation so this remains true.
- If any palette fails validation later, regenerate or edit it before including that world in `etc/worlds.list`.

### 9. Add validation tooling

Add a non-invasive validator script, for example:

```text
tools/validate-worlds.py
```

It should check:

- `etc/worlds.list` has at least 10 active entries.
- Every listed script exists and is executable.
- Every script calls `worldReset` before feature commands.
- Every script sets `waterColor`, `waterReflectionColor`, and at least three more water tuning commands.
- Every script sets `rdColor`.
- Every referenced palette exists.
- Every referenced palette has at least 5 distinct RGB colors.

The validator does not need to prove aesthetics. It only guards against missed wiring.

## World Profile Defaults

Use these as the first pass. Adjust values only if runtime testing shows a world is too noisy or too flat.

| World | Color cycle | Water character | Reaction colors | RD/feature setup |
| --- | ---: | --- | --- | --- |
| `default` | `8 30` | clear blue, medium speed, low rain | violet body, gold rim, teal accent | `rdRegime custom 0.012 0.088 0.044 0.064 0.062 0.067`, `rdRestart 6 0.035` |
| `coral-lagoon` | `10 30` | turquoise, bright reflection, soft roughness | indigo body, lemon rim, magenta accent | reaction on, `rdRestart 9 0.030` |
| `kelp-forest` | `7 30` | dark green-blue, slow, higher attenuation | rose body, pale amber rim, blue accent | physarum on, reaction on, `rdRestart 8 0.040` |
| `twilight-zone` | `6 30` | deep blue, low reflection, slow rain | peach body, cyan rim, lavender accent | abyss on, reaction subtle |
| `bioluminescence` | `14 30` | black-blue, glowing reflection, medium speed | warm coral body, electric blue rim, white-green accent | abyss on, reaction on, `rdRestart 12 0.025` |
| `hydrothermal-vents` | `11 30` | smoky teal, high attenuation, medium roughness | cyan body, orange rim, white accent | crust on, reaction on |
| `abyss` | `5 30` | near-black blue, slow, high absorption | amber body, blue rim, violet accent | abyss on, reaction sparse |
| `neon` | `18 30` | purple-blue water, high reflection, fast | lime body, magenta rim, cyan accent | reaction on, inverted regime |
| `arctic-crystal` | `9 30` | pale cyan, low roughness, slow | crimson body, gold rim, deep blue accent | crust on, reaction low |
| `alien-toxic` | `15 30` | acid green water, fast, high evaporation | purple body, orange rim, cyan accent | reaction on, physarum optional |
| `volcanic-inferno` | `13 30` | dark red/orange reflection, rough, active rain | cyan body, blue-white rim, green accent | crust on, reaction on, wave burst |
| `inverted-neon` | `16 30` | black/pink reflection, fast | yellow body, blue rim, green accent | reaction on, `rdRegime invert` |
| `lava-world` | `12 30` | molten orange reflection, high roughness | teal body, ice-blue rim, violet accent | crust on, reaction on, wave burst |

Do not use a one-hue palette family for any new palette. Every terrain palette must include at least 5 visually distinct colors, not merely 5 minor shade variations.

## Testing Plan

### Static checks

- Run the world validator.
- Check that all scripts are executable.
- Check that no world path contains the old hard-coded `~/src/arsandbox-5.1`.
- Check shader uniform count and registration/upload order.
- Confirm every active palette has at least 5 distinct colors.

### Build checks

- Build the project from a path without spaces if the existing build tooling requires that.
- Confirm `Sandbox.cpp`, `ReactionField`, `SurfaceRenderer`, `ElevationColorMap`, `WaterTable2`, and `AbyssGame.cpp` compile.
- Confirm GLSL shader compilation succeeds at app startup.

### Runtime checks

- Start the sandbox.
- Trigger `next-world.sh` manually and confirm:
  - water clears,
  - reaction pattern disappears,
  - new random reaction seeds appear,
  - crust/physarum/abyss state matches the new world,
  - water color and behavior visibly change,
  - reaction colors differ from the previous world.
- Temporarily set `worldCycleIntervalSec` to `10` seconds and verify automatic cycling through at least 3 worlds.
- Restore interval to `300` seconds.
- Use manual next/previous controls and verify the auto-cycle timer restarts.
- Verify color cycling slows to a complete stop after 30 seconds and does not snap back to the original palette.
- Verify squid drift/avoid movement is visibly faster while whale behavior is unchanged.

### Regression checks

- Existing commands still work:
  - `colorMap`
  - `colorCycle 0`
  - `colorCycle 1`
  - `waterColor`
  - `waterSpeed`
  - `rd on/off`
  - `rdSeed`
  - `rdClear`
  - `crustReset`
  - `physarumSeed`
  - `abyssReset`
- Switching worlds repeatedly does not grow memory, accumulate water, or leave stale overlay artifacts.

## Self-Review Corrections Included

These are common mistakes in this change set and the plan above already accounts for them:

- Do not use a single `Sandbox` boolean for water clearing; use a versioned clear so every GL context is reset.
- Do not call `setColorCycling(false)` when decay ends; that would restore the original palette instead of freezing the final colors.
- Do not leave `ReactionField::runSteps()` with an early disabled return before reset/seed work; that would preserve stale reaction textures.
- Do not add shader uniforms without increasing the uniform count and preserving registration/upload order.
- Do not rely on `setWaterLevel` for a true water reset; clear the quantity textures.
- Do not include `addWater` in the world reset sequence.
- Do not hard-code old absolute paths; the current workspace path contains spaces, so scripts must quote paths correctly.
- Do not make "5 distinct colors" mean 5 near-identical shades.

## Assumptions

- A world switch should restart simulation state inside the existing process, not literally kill and relaunch the application.
- The active world list should use the existing 13 worlds rather than inventing entirely new worlds for v1.
- Reaction GS inversion means swapping feed and kill values per terrain band, then clamping to sane ranges.
- The 30-second color-cycle slowdown is linear.
- Squid speed refers to kraken/squid movement in `AbyssGame.cpp`, not whales or other creatures.
- The implementation should preserve existing control-pipe commands and script workflows for compatibility.
