#!/usr/bin/env python3
"""Validate AR-sandbox world wiring.

This intentionally avoids executing shell scripts. It only expands the simple
helper style used by the world scripts: sourced functions containing send calls
and positional parameters.
"""

from __future__ import annotations

import argparse
import os
import re
import shlex
import stat
import sys
from pathlib import Path


WATER_EXTRAS = {
    "waterSpeed",
    "waterAttenuation",
    "waterRoughness",
    "waterAbsorption",
    "evaporationRate",
    "rainStrength",
}


def shlex_words(line: str) -> list[str]:
    try:
        return shlex.split(line, comments=True, posix=True)
    except ValueError:
        return []


def resolve_world(root: Path, entry: str) -> Path:
    path = Path(entry)
    if not path.is_absolute():
        path = root / path
    return path.resolve()


def command_words(command: str) -> list[str]:
    words = shlex_words(command)
    if words:
        return words
    return command.split()


def source_paths(root: Path, script: Path, text: str) -> list[Path]:
    paths: list[Path] = []
    script_dir = script.parent.resolve()

    for raw in text.splitlines():
        words = shlex_words(raw)
        if len(words) < 2 or words[0] not in {".", "source"}:
            continue

        target = words[1]
        if "world-lib.sh" not in target:
            continue

        candidates = [
            script_dir / "world-lib.sh",
            root / "bin" / "world-lib.sh",
            root / target,
        ]
        for candidate in candidates:
            if candidate.exists():
                paths.append(candidate.resolve())
                break

    return list(dict.fromkeys(paths))


def extract_functions(text: str) -> dict[str, list[str]]:
    functions: dict[str, list[str]] = {}
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        match = re.match(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*\(\)\s*\{\s*$", lines[i])
        if not match:
            i += 1
            continue

        name = match.group(1)
        body: list[str] = []
        depth = 1
        i += 1
        while i < len(lines) and depth:
            line = lines[i]
            stripped = line.strip()
            if re.match(r"^[A-Za-z_][A-Za-z0-9_]*\s*\(\)\s*\{\s*$", stripped):
                depth += 1
            elif stripped == "}":
                depth -= 1
                if depth == 0:
                    i += 1
                    break
            if depth:
                body.append(line)
            i += 1
        functions[name] = body

    return functions


def without_function_bodies(text: str) -> list[str]:
    output: list[str] = []
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        if re.match(r"^\s*[A-Za-z_][A-Za-z0-9_]*\s*\(\)\s*\{\s*$", lines[i]):
            depth = 1
            i += 1
            while i < len(lines) and depth:
                stripped = lines[i].strip()
                if re.match(r"^[A-Za-z_][A-Za-z0-9_]*\s*\(\)\s*\{\s*$", stripped):
                    depth += 1
                elif stripped == "}":
                    depth -= 1
                i += 1
            continue
        output.append(lines[i])
        i += 1
    return output


def substitute_positionals(line: str, args: list[str]) -> str:
    def replace_braced(match: re.Match[str]) -> str:
        index = int(match.group(1)) - 1
        return shlex.quote(args[index]) if 0 <= index < len(args) else ""

    def replace_plain(match: re.Match[str]) -> str:
        index = int(match.group(1)) - 1
        return shlex.quote(args[index]) if 0 <= index < len(args) else ""

    line = re.sub(r"\$\{([0-9]+)\}", replace_braced, line)
    line = re.sub(r"\$([0-9]+)", replace_plain, line)
    return line


def sent_commands(root: Path, script: Path) -> tuple[list[str], list[str]]:
    try:
        script_text = script.read_text(encoding="utf-8")
    except OSError as exc:
        return [], [f"cannot read script: {exc}"]

    functions: dict[str, list[str]] = {}
    for source in source_paths(root, script, script_text):
        try:
            functions.update(extract_functions(source.read_text(encoding="utf-8")))
        except OSError:
            pass

    commands: list[str] = []

    def interpret(lines: list[str], args: list[str] | None = None, depth: int = 0) -> None:
        if depth > 8:
            return
        args = args or []
        for raw in lines:
            line = substitute_positionals(raw, args)
            words = shlex_words(line)
            if not words:
                continue
            # A sourced sibling world script (e.g. alist sources default-world.sh) sends its commands first:
            sourced = script.parent / words[-1].rsplit("/", 1)[-1]
            if words[0] in {".", "source"} and sourced.name != "world-lib.sh" and sourced.is_file():
                commands.extend(sent_commands(root, sourced)[0])
                continue
            if words[0].startswith("#") or words[0] in {"set", ".", "source"}:
                continue
            if "=" in words[0] and not words[0].startswith(("send=", "world_reset=")):
                continue
            if words[0] == "send":
                if len(words) == 2:
                    commands.append(words[1])
                elif len(words) > 2:
                    commands.append(" ".join(words[1:]))
                continue
            if words[0] == "world_reset":
                commands.append("worldReset")
                continue
            if words[0] in functions:
                interpret(functions[words[0]], words[1:], depth + 1)

    interpret(without_function_bodies(script_text))
    return commands, []


def numeric(value: str) -> float | None:
    try:
        return float(value)
    except ValueError:
        return None


def palette_path(root: Path, arg: str) -> Path:
    path = Path(arg)
    if path.is_absolute():
        return path.resolve()
    if len(path.parts) == 1:
        return (root / "etc" / path).resolve()
    return (root / path).resolve()


def normalize_rgb(values: list[float]) -> tuple[int, int, int] | None:
    if len(values) != 3:
        return None
    if all(0.0 <= value <= 1.0 for value in values):
        values = [value * 255.0 for value in values]
    if not all(0.0 <= value <= 255.0 for value in values):
        return None
    return tuple(round(value) for value in values)  # type: ignore[return-value]


def distinct_count(colors: list[tuple[int, int, int]]) -> int:
    distinct: list[tuple[int, int, int]] = []
    for color in colors:
        if all(any(abs(color[i] - other[i]) > 8 for i in range(3)) for other in distinct):
            distinct.append(color)
    return len(distinct)


def palette_failures(root: Path, palette: Path) -> list[str]:
    failures: list[str] = []
    etc_dir = (root / "etc").resolve()

    try:
        palette.relative_to(etc_dir)
    except ValueError:
        failures.append(f"palette {palette} is not under etc/")
        return failures

    if not palette.exists():
        return [f"palette {palette.relative_to(root)} does not exist"]
    if palette.suffix != ".cpt":
        failures.append(f"palette {palette.relative_to(root)} is not a .cpt file")

    colors: list[tuple[int, int, int]] = []
    try:
        lines = palette.read_text(encoding="utf-8").splitlines()
    except OSError as exc:
        return [f"cannot read palette {palette.relative_to(root)}: {exc}"]

    for line_number, raw in enumerate(lines, start=1):
        stripped = raw.strip()
        if not stripped or stripped.startswith("#"):
            continue
        if stripped[0] in {"B", "F", "N"}:
            continue
        words = stripped.split()
        nums = [numeric(word) for word in words]
        if any(value is None for value in nums):
            failures.append(f"palette {palette.relative_to(root)} line {line_number} is not numeric")
            continue
        values = [value for value in nums if value is not None]
        candidates: list[list[float]] = []
        if len(values) == 4:
            candidates.append(values[1:4])
        elif len(values) >= 8:
            candidates.append(values[1:4])
            candidates.append(values[5:8])
        else:
            failures.append(f"palette {palette.relative_to(root)} line {line_number} has no RGB triple")
            continue
        for candidate in candidates:
            color = normalize_rgb(candidate)
            if color is None:
                failures.append(f"palette {palette.relative_to(root)} line {line_number} has invalid RGB values")
            else:
                colors.append(color)

    count = distinct_count(colors)
    if count < 5:
        failures.append(f"palette {palette.relative_to(root)} has only {count} distinct RGB colors")
    return failures


def validate_commands(root: Path, world: str, script: Path) -> list[str]:
    failures: list[str] = []
    commands, parse_failures = sent_commands(root, script)
    failures.extend(parse_failures)
    if not commands:
        failures.append("sends no commands")
        return failures

    words_by_command = [command_words(command) for command in commands]
    first_words = [words[0] for words in words_by_command if words]

    if not first_words or first_words[0] != "worldReset":
        failures.append("first command sent is not worldReset")

    if any(words and words[0] == "addWater" for words in words_by_command):
        failures.append("sends addWater")

    sent_names = {words[0] for words in words_by_command if words}
    if "waterColor" not in sent_names:
        failures.append("does not send waterColor")
    if "waterReflectionColor" not in sent_names:
        failures.append("does not send waterReflectionColor")
    extra_count = len(WATER_EXTRAS & sent_names)
    if extra_count < 3:
        failures.append(f"sends only {extra_count} extra water controls")

    rd_colors = [words for words in words_by_command if words and words[0] == "rdColor"]
    if not rd_colors:
        failures.append("does not send rdColor")
    for words in rd_colors:
        values = [numeric(word) for word in words[1:]]
        if len(values) != 9 or any(value is None for value in values):
            failures.append("rdColor does not have 9 numeric args")
            continue
        bad = [value for value in values if value is not None and not 0.0 <= value <= 1.0]
        if bad:
            failures.append("rdColor args are not all in [0,1]")

    seen_palettes: set[Path] = set()
    for words in words_by_command:
        if len(words) >= 2 and words[0].lower() == "colormap":
            palette = palette_path(root, words[1])
            if palette not in seen_palettes:
                seen_palettes.add(palette)
                failures.extend(palette_failures(root, palette))

    return failures


def read_worlds(root: Path) -> tuple[list[tuple[str, Path]], list[str]]:
    list_path = root / "etc" / "worlds.list"
    failures: list[str] = []
    worlds: list[tuple[str, Path]] = []

    if not list_path.exists():
        return worlds, ["etc/worlds.list does not exist"]

    try:
        lines = list_path.read_text(encoding="utf-8").splitlines()
    except OSError as exc:
        return worlds, [f"cannot read etc/worlds.list: {exc}"]

    for raw in lines:
        words = shlex_words(raw)
        if not words:
            continue
        entry = words[0]
        path = resolve_world(root, entry)
        worlds.append((entry, path))
        if not path.exists():
            failures.append(f"{entry} does not exist")
        elif not path.is_file():
            failures.append(f"{entry} is not a file")
        elif not os.access(path, os.X_OK):
            failures.append(f"{entry} is not executable")

    if len(worlds) < 10:
        failures.append(f"etc/worlds.list has only {len(worlds)} world entries")

    return worlds, failures


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate AR-sandbox world wiring.")
    parser.add_argument("--quiet", action="store_true", help="print only failures")
    args = parser.parse_args()

    root = Path(__file__).resolve().parent.parent
    failures: list[tuple[str, str]] = []

    worlds, list_failures = read_worlds(root)
    failures.extend(("worlds.list", failure) for failure in list_failures)

    for world, script in worlds:
        if not script.exists() or not script.is_file():
            continue
        for failure in validate_commands(root, world, script):
            failures.append((world, failure))

    for world, reason in failures:
        print(f"FAIL {world}: {reason}")

    if failures:
        if not args.quiet:
            print(f"{len(failures)} checks failed")
        return 1

    if not args.quiet:
        print(f"All worlds valid ({len(worlds)} worlds)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
