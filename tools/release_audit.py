#!/usr/bin/env python3
"""Reject research-only artifacts and unsafe release-tree residue."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parent.parent
EXCLUDED_TOP_LEVEL = {".git", ".briefs", "third_party"}
FORBIDDEN_COMPONENTS = {
    "decomp",
    "decompilation",
    "extracted-assets",
    "manuals",
    "reference-screenshots",
    "roms",
}
FORBIDDEN_SUFFIXES = {
    ".gb",
    ".gba",
    ".mc0",
    ".mc1",
    ".mc2",
    ".n64",
    ".nes",
    ".rom",
    ".sfc",
    ".smc",
    ".z64",
}
FORBIDDEN_NAMES = {
    "aram.bin",
    "cgram.bin",
    "oam.bin",
    "state-preview.png",
    "vram.bin",
    "wram.bin",
}
FORBIDDEN_HASHES = {
    # Research-only commercial ROM payloads.
    "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb",
    "c865fb17e8c59a21d32b9a605319241fa74ec732e3f0ee58f5d7fcbd8ee57c6b",
    # Official reference manual and non-runtime promotional film.
    "7a5bffedbe057e79fb7f49462e137dfd5ec66b82c6ec646d920bcdb3be836413",
    "80c60d7cbd65f6865fd8c8b2c59dae12c1c2fe67716fde42b5a52508f65f1113",
    # Unmodified Kilix brand reference; compiled original derivatives have
    # their own production provenance and hashes.
    "b4597f00736134b7647cceb0d6bae6e21260e7f0b968b0b88c871961cb961ad7",
}
TEXT_NAMES = {"Makefile", ".gitignore", ".gitmodules"}
TEXT_SUFFIXES = {
    ".c",
    ".h",
    ".json",
    ".md",
    ".py",
    ".sh",
    ".txt",
}
SECRET_PATTERNS = (
    re.compile(
        r"-----BEGIN (?:RSA |EC |OPENSSH )?"
        + "PRIVATE" + " KEY-----"
    ),
    re.compile(r"\b" + "gh" + r"p_[A-Za-z0-9]{24,}\b"),
    re.compile(r"\bgithub_" + r"pat_[A-Za-z0-9_]{24,}\b"),
)


def production_files() -> list[Path]:
    files: list[Path] = []
    for directory, names, filenames in os.walk(ROOT):
        relative = Path(directory).relative_to(ROOT)
        if relative.parts:
            top = relative.parts[0]
            names[:] = [
                name
                for name in names
                if name not in EXCLUDED_TOP_LEVEL
                and name != "__pycache__"
                and not name.startswith("build")
            ]
            if top in EXCLUDED_TOP_LEVEL or top.startswith("build"):
                names[:] = []
                continue
        else:
            names[:] = [
                name
                for name in names
                if name not in EXCLUDED_TOP_LEVEL
                and name != "__pycache__"
                and not name.startswith("build")
            ]
        for filename in filenames:
            path = Path(directory) / filename
            if path == ROOT / "legend-of-kilix" or filename.endswith(
                (".o", ".d", ".pyc", ".ppm")
            ):
                continue
            files.append(path)
    return sorted(files)


def fail(message: str) -> None:
    raise RuntimeError(message)


def audit_path(path: Path) -> None:
    relative = path.relative_to(ROOT)
    lowered_parts = {part.lower() for part in relative.parts}
    if lowered_parts & FORBIDDEN_COMPONENTS:
        fail(f"research-only directory in release tree: {relative}")
    if path.suffix.lower() in FORBIDDEN_SUFFIXES:
        fail(f"research-only file type in release tree: {relative}")
    if path.name.lower() in FORBIDDEN_NAMES or ".dump." in path.name.lower():
        fail(f"research-state artifact in release tree: {relative}")
    if path.is_symlink():
        resolved = path.resolve()
        try:
            resolved.relative_to(ROOT)
        except ValueError:
            fail(f"release symlink escapes repository: {relative}")
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if digest in FORBIDDEN_HASHES:
        fail(f"known research-only hash in release tree: {relative}")


def audit_text(path: Path) -> None:
    if path.name not in TEXT_NAMES and path.suffix.lower() not in TEXT_SUFFIXES:
        return
    text = path.read_text(encoding="utf-8")
    relative = path.relative_to(ROOT)
    if "/" + "home" + "/" in text or "\\" + "Users" + "\\" in text:
        fail(f"private absolute path in release text: {relative}")
    for pattern in SECRET_PATTERNS:
        if pattern.search(text):
            fail(f"credential-like text in release tree: {relative}")


def audit_manifests() -> None:
    required = (
        ROOT / "ASSET-NOTICE.md",
        ROOT / "assets/audio/manifest.json",
        ROOT / "assets/audio/provenance.json",
        ROOT / "assets/graphics/manifest.json",
        ROOT / "assets/graphics/PROVENANCE.md",
        ROOT / "packaging/kilix-content.json",
    )
    for path in required:
        if not path.is_file():
            fail(f"required release record is missing: {path.relative_to(ROOT)}")
    graphics = json.loads(
        (ROOT / "assets/graphics/manifest.json").read_text(encoding="utf-8")
    )
    clean_room = graphics.get("clean_room", {})
    if clean_room.get("commercial_reference_images_used_as_generation_inputs"):
        fail("graphics manifest does not assert the clean-room boundary")
    audio = json.loads(
        (ROOT / "assets/audio/manifest.json").read_text(encoding="utf-8")
    )
    if audio.get("commercial_reference_audio_used") is not False:
        fail("audio manifest does not reject commercial reference audio")
    catalog = json.loads(
        (ROOT / "packaging/kilix-content.json").read_text(encoding="utf-8")
    )
    entry = catalog.get("content", [{}])[0]
    source = entry.get("source", {})
    if not re.fullmatch(r"[0-9a-f]{40}", str(source.get("ref", ""))):
        fail("release catalog source ref is not a full Git commit")
    # The front end and play both read SGR pixel mouse reports, and the
    # world compiler runs during the build, so the row must say so.
    capabilities = entry.get("capabilities", [])
    for capability in ("kitty-graphics", "kitty-keyboard", "kitty-mouse"):
        if capability not in capabilities:
            fail(f"release catalog lacks the {capability} capability")
    if entry.get("build") != ["make", "all"]:
        fail("release catalog build is not `make all`")


def main() -> int:
    try:
        files = production_files()
        for path in files:
            audit_path(path)
            audit_text(path)
        audit_manifests()
    except (OSError, UnicodeError, ValueError, RuntimeError) as error:
        print(f"release audit failed: {error}", file=sys.stderr)
        return 1
    print(
        "PASS: release boundary "
        f"{len(files)} files, denylisted names/hashes absent, "
        "private paths/secrets absent, provenance records present"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
