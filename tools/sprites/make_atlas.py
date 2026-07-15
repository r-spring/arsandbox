#!/usr/bin/env python3
"""Pack abyss creature flipbook frames into a single RGBA atlas."""

import argparse
import glob
import json
import os
import shutil
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

from PIL import Image


ATLAS_SIZE = 2048
WHALE_FRAME_SIZE = 256
SQUID_FRAME_SIZE = 128
OCEAN_SOURCE_CELL_SIZE = 48
AMBIENT_FRAME_SIZE = 96
GULL_FRAME_SIZE = 64
GUTTER = 2
CLIP_ORDER = (
    "WHALE_SWIM",
    "WHALE_ATTACK",
    "KRAKEN_IDLE",
    "KRAKEN_ATTACK",
    "KRAKEN_DEATH",
    "AMB_FISH_GREEN",
    "AMB_RAY_DARK",
    "AMB_RAY_BROWN",
    "AMB_CRAB",
    "AMB_FISH_BLUE",
    "AMB_TURTLE",
    "GULL",
)
FPS = {
    "WHALE_SWIM": 8,
    "WHALE_ATTACK": 10,
    "KRAKEN_IDLE": 10,
    "KRAKEN_ATTACK": 14,
    "KRAKEN_DEATH": 12,
    "AMB_FISH_GREEN": 6,
    "AMB_RAY_DARK": 4,
    "AMB_RAY_BROWN": 4,
    "AMB_CRAB": 5,
    "AMB_FISH_BLUE": 6,
    "AMB_TURTLE": 4,
    "GULL": 6,
}


@dataclass(frozen=True)
class PackedFrame:
    clip: str
    image: Image.Image
    x: int
    y: int
    size: int


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_args() -> argparse.Namespace:
    root = repo_root()
    parser = argparse.ArgumentParser(
        description="Build abyss sprite atlas and metadata from creature frame sources."
    )
    parser.add_argument("--squid-dir", default=str(root / "assets/sprites-src/squid_frames"))
    parser.add_argument("--whale-swim-glob", default=str(root / "assets/sprites-src/spermwhale_frames/swim_*.png"))
    parser.add_argument("--whale-attack-glob", default=str(root / "assets/sprites-src/spermwhale_frames/attack_*.png"))
    parser.add_argument("--ocean-creatures-1", default=str(root / "assets/sprites-src/Ocean Creatures 1.png"))
    parser.add_argument("--ocean-creatures-2", default=str(root / "assets/sprites-src/Ocean Creatures 2.png"))
    parser.add_argument("--ocean-creatures-3", default=str(root / "assets/sprites-src/Ocean Creatures 3.png"))
    parser.add_argument("--gull-glob", default=str(root / "assets/sprites-src/gull_frames/gull_*.png"))
    parser.add_argument("--atlas-out", default=str(root / "etc/abyss-sprites/atlas.png"))
    parser.add_argument("--json-out", default=str(root / "etc/abyss-sprites/atlas.json"))
    parser.add_argument("--header-out", default=str(root / "AbyssSpriteDefs.h"))
    parser.add_argument("--cpp-out", default=str(root / "AbyssSpriteDefs.cpp"))
    parser.add_argument("--sources-out", default=str(root / "assets/sprites-src/SOURCES.md"))
    parser.add_argument("--atlas-size", type=int, default=ATLAS_SIZE)
    parser.add_argument("--selftest", action="store_true", help="Run a synthetic /tmp-only invariant test.")
    return parser.parse_args()


def ensure_rgba(path: Path) -> Image.Image:
    img = Image.open(path)
    if img.mode != "RGBA":
        img = img.convert("RGBA")
    return img


def iter_squid_frames(squid_dir: Path) -> list[tuple[str, Image.Image]]:
    """Giant squid clips rendered from the Meshy model (assets/sprites-src/
    squid_frames/{idle,attack,death}_*.png, 512x512 RGBA), downscaled to the
    256 cell like the whale. Replaces the retired MutterPixel 17-frame strips."""
    specs = (
        ("KRAKEN_IDLE", "idle"),
        ("KRAKEN_ATTACK", "attack"),
        ("KRAKEN_DEATH", "death"),
    )
    frames: list[tuple[str, Image.Image]] = []
    for clip, name in specs:
        paths = sorted(squid_dir.glob(f"{name}_*.png"))
        if not paths:
            raise ValueError(f"no {clip} frames matched {squid_dir}/{name}_*.png")
        for path in paths:
            frame = ensure_rgba(path)
            if frame.size != (512, 512):
                raise ValueError(f"{path} must be 512x512 RGBA, got {frame.size[0]}x{frame.size[1]}")
            frames.append((clip, frame.resize((WHALE_FRAME_SIZE, WHALE_FRAME_SIZE), Image.Resampling.LANCZOS)))
    return frames


def iter_whale_clip_frames(clip: str, whale_glob: str) -> list[tuple[str, Image.Image]]:
    paths = [Path(p) for p in sorted(glob.glob(whale_glob))]
    if not paths:
        raise ValueError(f"no {clip} frames matched {whale_glob!r}")
    frames: list[tuple[str, Image.Image]] = []
    for path in paths:
        frame = ensure_rgba(path)
        if frame.size != (512, 512):
            raise ValueError(f"{path} must be 512x512 RGBA, got {frame.size[0]}x{frame.size[1]}")
        frame = frame.resize((WHALE_FRAME_SIZE, WHALE_FRAME_SIZE), Image.Resampling.LANCZOS)
        frames.append((clip, frame))
    return frames


def iter_whale_frames(swim_glob: str, attack_glob: str) -> list[tuple[str, Image.Image]]:
    return iter_whale_clip_frames("WHALE_SWIM", swim_glob) + iter_whale_clip_frames("WHALE_ATTACK", attack_glob)


def iter_ocean_creature_clip_frames(clip: str, sheet_path: Path, row: int, cols: tuple[int, ...]) -> list[tuple[str, Image.Image]]:
    sheet = ensure_rgba(sheet_path)
    frames: list[tuple[str, Image.Image]] = []
    for col in cols:
        x0 = col * OCEAN_SOURCE_CELL_SIZE
        y0 = row * OCEAN_SOURCE_CELL_SIZE
        x1 = x0 + OCEAN_SOURCE_CELL_SIZE
        y1 = y0 + OCEAN_SOURCE_CELL_SIZE
        if x1 > sheet.size[0] or y1 > sheet.size[1]:
            raise ValueError(
                f"{sheet_path} is too small for {clip} cell row {row} col {col}: "
                f"got {sheet.size[0]}x{sheet.size[1]}"
            )
        frame = sheet.crop((x0, y0, x1, y1))
        # Row-0 art faces head-up except the turtle sheet, whose row 0 faces
        # head-down (it swam backwards on the rig, owner report 2026-07-15):
        frame = frame.rotate(90 if clip == "AMB_TURTLE" else -90)
        frame = frame.resize((AMBIENT_FRAME_SIZE, AMBIENT_FRAME_SIZE), Image.Resampling.NEAREST)
        frames.append((clip, frame))
    return frames


def iter_ocean_creature_frames(creatures_1: Path, creatures_2: Path, creatures_3: Path) -> list[tuple[str, Image.Image]]:
    specs = (
        ("AMB_FISH_GREEN", creatures_1, 0, (0, 1, 2)),
        ("AMB_RAY_DARK", creatures_1, 0, (3, 4, 5)),
        ("AMB_RAY_BROWN", creatures_1, 0, (6, 7, 8)),
        ("AMB_CRAB", creatures_1, 0, (9, 10, 11)),
        ("AMB_FISH_BLUE", creatures_2, 0, (0, 1, 2)),
        ("AMB_TURTLE", creatures_3, 0, (3, 4, 5)),
    )
    frames: list[tuple[str, Image.Image]] = []
    for clip, sheet_path, row, cols in specs:
        frames.extend(iter_ocean_creature_clip_frames(clip, sheet_path, row, cols))
    return frames


def iter_gull_frames(gull_glob: str) -> list[tuple[str, Image.Image]]:
    paths = [Path(p) for p in sorted(glob.glob(gull_glob))]
    if not paths:
        raise ValueError(f"no GULL frames matched {gull_glob!r}")
    frames: list[tuple[str, Image.Image]] = []
    for path in paths:
        frame = ensure_rgba(path)
        if frame.size != (GULL_FRAME_SIZE, GULL_FRAME_SIZE):
            raise ValueError(
                f"{path} must be {GULL_FRAME_SIZE}x{GULL_FRAME_SIZE} RGBA, got {frame.size[0]}x{frame.size[1]}"
            )
        frames.append(("GULL", frame))
    return frames


def dilate_transparent_rgb(img: Image.Image, passes: int = 8) -> Image.Image:
    if img.mode != "RGBA":
        raise ValueError("RGB dilation expects RGBA images")
    width, height = img.size
    pixels = list(img.getdata())
    for _ in range(passes):
        next_pixels = pixels[:]
        changed = False
        for y in range(height):
            for x in range(width):
                idx = y * width + x
                if pixels[idx][3] != 0:
                    continue
                rs = gs = bs = count = 0
                for ny in range(max(0, y - 1), min(height, y + 2)):
                    for nx in range(max(0, x - 1), min(width, x + 2)):
                        if nx == x and ny == y:
                            continue
                        nr, ng, nb, na = pixels[ny * width + nx]
                        if na > 0:
                            rs += nr
                            gs += ng
                            bs += nb
                            count += 1
                if count:
                    next_pixels[idx] = (rs // count, gs // count, bs // count, 0)
                    changed = True
        pixels = next_pixels
        if not changed:
            break
    out = Image.new("RGBA", img.size)
    out.putdata(pixels)
    return out


def paste_with_gutter(atlas: Image.Image, frame: Image.Image, x: int, y: int) -> None:
    frame = dilate_transparent_rgb(frame)
    size = frame.size[0]
    if frame.size != (size, size):
        raise ValueError(f"frames must be square, got {frame.size[0]}x{frame.size[1]}")
    atlas.paste(frame, (x, y))

    left = frame.crop((0, 0, 1, size)).resize((GUTTER, size))
    right = frame.crop((size - 1, 0, size, size)).resize((GUTTER, size))
    top = frame.crop((0, 0, size, 1)).resize((size, GUTTER))
    bottom = frame.crop((0, size - 1, size, size)).resize((size, GUTTER))
    atlas.paste(left, (x - GUTTER, y))
    atlas.paste(right, (x + size, y))
    atlas.paste(top, (x, y - GUTTER))
    atlas.paste(bottom, (x, y + size))

    atlas.paste(frame.crop((0, 0, 1, 1)).resize((GUTTER, GUTTER)), (x - GUTTER, y - GUTTER))
    atlas.paste(frame.crop((size - 1, 0, size, 1)).resize((GUTTER, GUTTER)), (x + size, y - GUTTER))
    atlas.paste(frame.crop((0, size - 1, 1, size)).resize((GUTTER, GUTTER)), (x - GUTTER, y + size))
    atlas.paste(frame.crop((size - 1, size - 1, size, size)).resize((GUTTER, GUTTER)), (x + size, y + size))


def pack(frames: list[tuple[str, Image.Image]], atlas_size: int) -> list[PackedFrame]:
    if atlas_size & (atlas_size - 1):
        raise ValueError(f"atlas size {atlas_size} is not power-of-two")

    by_size: dict[int, list[tuple[int, str, Image.Image]]] = {}
    for index, (clip, frame) in enumerate(frames):
        if frame.mode != "RGBA":
            raise ValueError("all frames must be RGBA")
        if frame.size[0] != frame.size[1]:
            raise ValueError(f"{clip} frame must be square, got {frame.size[0]}x{frame.size[1]}")
        by_size.setdefault(frame.size[0], []).append((index, clip, frame))

    packed: list[PackedFrame] = []
    y = GUTTER
    for size in sorted(by_size, reverse=True):
        cell = size + GUTTER * 2
        frames_per_row = atlas_size // cell
        if frames_per_row < 1:
            raise ValueError(f"atlas {atlas_size} is too small for {size}px frames with {GUTTER}px gutters")
        for i, (_index, clip, frame) in enumerate(by_size[size]):
            row, col = divmod(i, frames_per_row)
            x = GUTTER + col * cell
            frame_y = y + row * cell
            if x + size + GUTTER > atlas_size or frame_y + size + GUTTER > atlas_size:
                used_rows = (len(by_size[size]) + frames_per_row - 1) // frames_per_row
                needed_height = y + used_rows * cell
                raise ValueError(
                    f"{len(frames)} frames do not fit in {atlas_size}x{atlas_size}: "
                    f"failed while packing {len(by_size[size])} frames at {size}px with "
                    f"{GUTTER}px gutters; needed height reaches {needed_height}px"
                )
            packed.append(PackedFrame(clip, frame, x, frame_y, size))
        rows = (len(by_size[size]) + frames_per_row - 1) // frames_per_row
        y += rows * cell
    return packed


def uv_rect(frame: PackedFrame, atlas_size: int) -> dict[str, float]:
    inset = 0.5 / atlas_size
    u0 = frame.x / atlas_size + inset
    u1 = (frame.x + frame.size) / atlas_size - inset
    # JSON uses GL bottom-left V coordinates while x/y packing is image-space top-left.
    v0 = 1.0 - (frame.y + frame.size) / atlas_size + inset
    v1 = 1.0 - frame.y / atlas_size - inset
    return {"u0": u0, "v0": v0, "u1": u1, "v1": v1}


def metadata(packed: list[PackedFrame], atlas_size: int) -> dict[str, object]:
    clips: dict[str, object] = {}
    for clip in CLIP_ORDER:
        clips[clip] = {
            "fps": FPS[clip],
            "frames": [uv_rect(frame, atlas_size) for frame in packed if frame.clip == clip],
        }
    return {"atlasSize": atlas_size, "clips": clips}


def write_cpp(packed: list[PackedFrame], atlas_size: int, header_out: Path, cpp_out: Path) -> None:
    generated = "// generated by tools/sprites/make_atlas.py — do not edit"
    first: dict[str, int] = {}
    count: dict[str, int] = {}
    index = 0
    for clip in CLIP_ORDER:
        first[clip] = index
        clip_count = sum(1 for frame in packed if frame.clip == clip)
        count[clip] = clip_count
        index += clip_count

    enum_items = ", ".join(f"{clip}={i}" for i, clip in enumerate(CLIP_ORDER))
    enum_items = f"{enum_items}, NUM_CLIPS={len(CLIP_ORDER)}"

    header = f"""{generated}
#pragma once

namespace AbyssSprites {{
struct Frame {{ float u0, v0, u1, v1; }};
struct Clip {{ int firstFrame, frameCount; float fps; }};
enum ClipId {{ {enum_items} }};
extern const Frame frames[];
extern const int numFrames;
extern const Clip clips[NUM_CLIPS];
}}
"""
    rects = [uv_rect(frame, atlas_size) for frame in packed]
    frame_lines = "\n".join(
        f"    {{{r['u0']:.9f}f, {r['v0']:.9f}f, {r['u1']:.9f}f, {r['v1']:.9f}f}},"
        for r in rects
    )
    clip_lines = "\n".join(
        f"    {{{first[clip]}, {count[clip]}, {float(FPS[clip]):.1f}f}},"
        for clip in CLIP_ORDER
    )
    cpp = f"""{generated}
#include "AbyssSpriteDefs.h"

namespace AbyssSprites {{
const Frame frames[] = {{
{frame_lines}
}};
const int numFrames = {len(packed)};
const Clip clips[NUM_CLIPS] = {{
{clip_lines}
}};
}}
"""
    header_out.parent.mkdir(parents=True, exist_ok=True)
    cpp_out.parent.mkdir(parents=True, exist_ok=True)
    header_out.write_text(header, encoding="utf-8")
    cpp_out.write_text(cpp, encoding="utf-8")


def write_sources(path: Path) -> None:
    text = """# Sprite Asset Sources

- Giant Squid Boss: MutterPixel Studio commercial license; see `Giant Squid Boss/README.txt`. No resell, NFT, or AI-training use.
- `whale.glb`: Quaternius CC0 via poly.pizza.
- `Ocean Creatures`, `PixelCreatures`, and `SharkandOrangeFish`: user-supplied packs pending phase-2 use.
"""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def build(args: argparse.Namespace) -> None:
    frames = (
        iter_whale_frames(args.whale_swim_glob, args.whale_attack_glob)
        + iter_squid_frames(Path(args.squid_dir))
        + iter_ocean_creature_frames(
            Path(args.ocean_creatures_1),
            Path(args.ocean_creatures_2),
            Path(args.ocean_creatures_3),
        )
        + iter_gull_frames(args.gull_glob)
    )
    packed = pack(frames, args.atlas_size)

    atlas = Image.new("RGBA", (args.atlas_size, args.atlas_size), (0, 0, 0, 0))
    for frame in packed:
        paste_with_gutter(atlas, frame.image, frame.x, frame.y)

    atlas_out = Path(args.atlas_out)
    json_out = Path(args.json_out)
    atlas_out.parent.mkdir(parents=True, exist_ok=True)
    json_out.parent.mkdir(parents=True, exist_ok=True)
    atlas.save(atlas_out)
    json_out.write_text(json.dumps(metadata(packed, args.atlas_size), indent=2) + "\n", encoding="utf-8")
    write_cpp(packed, args.atlas_size, Path(args.header_out), Path(args.cpp_out))
    write_sources(Path(args.sources_out))


def make_test_frame(color: tuple[int, int, int, int], size: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    for y in range(size // 4, size * 3 // 4):
        for x in range(size // 4, size * 3 // 4):
            img.putpixel((x, y), color)
    return img


def write_selftest_inputs(root: Path) -> tuple[Path, str, str, Path, Path, Path, str]:
    squid_dir = root / "squid_frames"
    whale_dir = root / "spermwhale_frames"
    gull_dir = root / "gull_frames"
    squid_dir.mkdir(parents=True)
    whale_dir.mkdir(parents=True)
    gull_dir.mkdir(parents=True)
    for name, color in (("idle", (255, 0, 0, 255)), ("attack", (0, 255, 0, 255)), ("death", (0, 0, 255, 255))):
        for i in range(8):
            make_test_frame(color, 512).save(squid_dir / f"{name}_{i:02d}.png")
    for clip_name, color_base in (("swim", 32), ("attack", 96)):
        for i in range(8):
            make_test_frame((128, color_base + i * 16, 200, 255), 512).save(whale_dir / f"{clip_name}_{i:02d}.png")
    creature_1 = root / "Ocean Creatures 1.png"
    creature_2 = root / "Ocean Creatures 2.png"
    creature_3 = root / "Ocean Creatures 3.png"
    for path, cols, color_base in (
        (creature_1, 12, 32),
        (creature_2, 3, 96),
        (creature_3, 6, 160),
    ):
        sheet = Image.new("RGBA", (cols * OCEAN_SOURCE_CELL_SIZE, OCEAN_SOURCE_CELL_SIZE), (0, 0, 0, 0))
        for col in range(cols):
            sheet.paste(make_test_frame((color_base + col * 4, 180, 64, 255), OCEAN_SOURCE_CELL_SIZE), (col * OCEAN_SOURCE_CELL_SIZE, 0))
        sheet.save(path)
    for i in range(4):
        make_test_frame((220, 220, 220 - i * 24, 255), GULL_FRAME_SIZE).save(gull_dir / f"gull_{i:02d}.png")
    return (
        squid_dir,
        str(whale_dir / "swim_*.png"),
        str(whale_dir / "attack_*.png"),
        creature_1,
        creature_2,
        creature_3,
        str(gull_dir / "gull_*.png"),
    )


def assert_no_bad_adjacent_rgb(atlas: Image.Image) -> None:
    width, height = atlas.size
    pixels = atlas.load()
    for y in range(height):
        for x in range(width):
            r, g, b, a = pixels[x, y]
            if a != 0 or (r, g, b) != (0, 0, 0):
                continue
            for ny in range(max(0, y - 1), min(height, y + 2)):
                for nx in range(max(0, x - 1), min(width, x + 2)):
                    if pixels[nx, ny][3] > 0:
                        raise AssertionError(f"transparent black texel adjacent to opaque texel at {x},{y}")


def selftest() -> None:
    tmp = Path(tempfile.mkdtemp(prefix="make_atlas_selftest_", dir="/tmp"))
    try:
        (
            squid_dir,
            whale_swim_glob,
            whale_attack_glob,
            creature_1,
            creature_2,
            creature_3,
            gull_glob,
        ) = write_selftest_inputs(tmp)
        args = argparse.Namespace(
            squid_dir=str(squid_dir),
            whale_swim_glob=whale_swim_glob,
            whale_attack_glob=whale_attack_glob,
            ocean_creatures_1=str(creature_1),
            ocean_creatures_2=str(creature_2),
            ocean_creatures_3=str(creature_3),
            gull_glob=gull_glob,
            atlas_out=str(tmp / "out/atlas.png"),
            json_out=str(tmp / "out/atlas.json"),
            header_out=str(tmp / "out/AbyssSpriteDefs.h"),
            cpp_out=str(tmp / "out/AbyssSpriteDefs.cpp"),
            sources_out=str(tmp / "out/SOURCES.md"),
            atlas_size=ATLAS_SIZE,
        )
        build(args)
        atlas = Image.open(args.atlas_out).convert("RGBA")
        if atlas.size != (ATLAS_SIZE, ATLAS_SIZE):
            raise AssertionError(f"atlas size is {atlas.size}, expected {(ATLAS_SIZE, ATLAS_SIZE)}")
        if ATLAS_SIZE & (ATLAS_SIZE - 1):
            raise AssertionError("atlas size is not power-of-two")
        data = json.loads(Path(args.json_out).read_text(encoding="utf-8"))
        if data["atlasSize"] != ATLAS_SIZE:
            raise AssertionError("metadata atlasSize mismatch")
        expected_counts = {
            "WHALE_SWIM": 8,
            "WHALE_ATTACK": 8,
            "KRAKEN_IDLE": 8,
            "KRAKEN_ATTACK": 8,
            "KRAKEN_DEATH": 8,
            "AMB_FISH_GREEN": 3,
            "AMB_RAY_DARK": 3,
            "AMB_RAY_BROWN": 3,
            "AMB_CRAB": 3,
            "AMB_FISH_BLUE": 3,
            "AMB_TURTLE": 3,
            "GULL": 4,
        }
        if sum(expected_counts.values()) != 62:
            raise AssertionError("selftest geometry should simulate 62 real frames")
        fit_probe = pack(
            [("WHALE_SWIM", make_test_frame((255, 0, 0, 255), WHALE_FRAME_SIZE)) for _ in range(16)]
            + [("KRAKEN_IDLE", make_test_frame((0, 255, 0, 255), WHALE_FRAME_SIZE)) for _ in range(24)]
            + [("AMB_FISH_GREEN", make_test_frame((0, 0, 255, 255), AMBIENT_FRAME_SIZE)) for _ in range(18)]
            + [("GULL", make_test_frame((255, 255, 0, 255), GULL_FRAME_SIZE)) for _ in range(4)],
            ATLAS_SIZE,
        )
        if len(fit_probe) != 62 or max(frame.y + frame.size + GUTTER for frame in fit_probe) > ATLAS_SIZE:
            raise AssertionError("16x256 + 24x256 + 18x96 + 4x64 frames must fit in a 2048 atlas")
        inset = 0.5 / ATLAS_SIZE
        for clip in CLIP_ORDER:
            frames = data["clips"][clip]["frames"]
            if len(frames) != expected_counts[clip]:
                raise AssertionError(f"{clip} has {len(frames)} frames, expected {expected_counts[clip]}")
            if clip.startswith("WHALE_"):
                expected_size = WHALE_FRAME_SIZE
            elif clip.startswith("KRAKEN_"):
                expected_size = WHALE_FRAME_SIZE  # Meshy squid renders pack at the 256 cell
            elif clip == "GULL":
                expected_size = GULL_FRAME_SIZE
            else:
                expected_size = AMBIENT_FRAME_SIZE
            expected_uv_size = (expected_size - 1) / ATLAS_SIZE
            for rect in frames:
                if not (0.0 < rect["u0"] < rect["u1"] < 1.0 and 0.0 < rect["v0"] < rect["v1"] < 1.0):
                    raise AssertionError(f"bad UV rect {rect}")
                width = rect["u1"] - rect["u0"]
                height = rect["v1"] - rect["v0"]
                if abs(width - expected_uv_size) > inset or abs(height - expected_uv_size) > inset:
                    raise AssertionError(f"UV rect does not include half-texel inset: {rect}")
        header = Path(args.header_out).read_text(encoding="utf-8")
        cpp = Path(args.cpp_out).read_text(encoding="utf-8")
        expected_enum = (
            "WHALE_SWIM=0, WHALE_ATTACK=1, KRAKEN_IDLE=2, KRAKEN_ATTACK=3, KRAKEN_DEATH=4, "
            "AMB_FISH_GREEN=5, AMB_RAY_DARK=6, AMB_RAY_BROWN=7, AMB_CRAB=8, "
            "AMB_FISH_BLUE=9, AMB_TURTLE=10, GULL=11, NUM_CLIPS=12"
        )
        if expected_enum not in header:
            raise AssertionError("generated header enum order mismatch")
        if "const int numFrames = 62;" not in cpp:
            raise AssertionError("generated cpp frame count mismatch")
        assert_no_bad_adjacent_rgb(atlas)
        print(f"selftest ok: {tmp}")
    finally:
        shutil.rmtree(tmp)


def main() -> int:
    args = parse_args()
    try:
        if args.selftest:
            selftest()
        else:
            build(args)
    except (OSError, ValueError, AssertionError) as exc:
        print(f"make_atlas.py: error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
