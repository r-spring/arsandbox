# AR-Sandbox World System

## Overview

The sandbox has a **permanent catalog** of every world and a **curated active rotation** that the arcade buttons cycle through at runtime. Nothing is ever deleted — adding a new world means adding it to the catalog; choosing what plays tonight means editing the rotation.

| File | Purpose |
|---|---|
| `etc/worlds.catalog` | Master list of every world (`id\|script\|theme\|label`). Never shrinks. |
| `etc/worlds.list` | The **active rotation** — what next/prev actually cycles. Edit via `curate-worlds.sh`. |
| `etc/worlds.list.bak` | The original factory default (5 fantasy worlds). Used only by `reset`. |
| `etc/worlds.list.prev` | Rolling undo — the previous rotation before the last change. |
| `etc/playlists/` | Named sets of catalog ids (`.playlist` files). |

## Nightly workflow

Before going live, pick a theme or custom set:

```bash
# Full nautical descent (shallow → Coral Lagoon → Abyss → deep)
bin/curate-worlds.sh use nautical

# Everything — all 11 worlds
bin/curate-worlds.sh use all

# Just the original five fantasy worlds
bin/curate-worlds.sh use fantasy

# Hand-pick a dramatic nighttime set
bin/curate-worlds.sh set bioluminescence abyss twilight-zone

# Check what's currently curated
bin/curate-worlds.sh active

# See the full catalog (● = in tonight's rotation)
bin/curate-worlds.sh list
```

Fine-grained edits:

```bash
bin/curate-worlds.sh add neon           # append one world
bin/curate-worlds.sh remove inverted-neon   # drop one world
bin/curate-worlds.sh reset              # restore factory default (fantasy five)
```

## The arcade buttons

`bin/next-world.sh` and `bin/previous-world.sh` read `etc/worlds.list` and track the current position in `/tmp/arsandbox-current-world`. Whenever you change the rotation with `curate-worlds.sh`, the index automatically resets to world 1 so the next button press starts from the beginning of whatever you just curated.

## Nothing is ever deprecated

Every world script (`bin/*.sh`) and every colormap (`etc/*.cpt`) stays on disk permanently. The catalog is append-only. To stop a world from appearing tonight, use `curate-worlds.sh remove <id>` or switch to a playlist that omits it — the world stays in the catalog and can be re-added at any time.

## Adding a new world

1. Write the world script in `bin/<name>.sh` and make it executable.
2. Add its colormap to `etc/<Name>.cpt` if it has one.
3. Add a line to `etc/worlds.catalog`:
   ```
   my-world|~/src/arsandbox-5.1/bin/my-world.sh|fantasy|My World
   ```
4. Optionally add its id to a playlist file in `etc/playlists/`.
5. Use `curate-worlds.sh add my-world` to include it tonight.
