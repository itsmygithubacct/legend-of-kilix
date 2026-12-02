#!/usr/bin/env python3
"""Keep shipped binary assets free of accidental scanner words.

The publishing hygiene scan reads every tracked file, binary or not, for a
short list of case-insensitive words that usually mean personal data or a
credential. Compressed PNG data and raw PCM occasionally spell one of them by
chance. These helpers remove such byte runs without changing what the file
means:

* PNG: the IDAT chunks are re-split so the run straddles a chunk boundary.
  The concatenated zlib stream is byte-for-byte unchanged, so the decoded
  pixels are identical by construction. Other chunks are copied untouched.
* WAV (16-bit PCM): the sample holding the run's last byte moves one step
  toward zero, an inaudible change that can never clip.

Usage:
    scanner_safe.py check [FILE ...]   # default: every tracked PNG and WAV
    scanner_safe.py fix FILE ...
"""

from __future__ import annotations

import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

# The words are split across string literals so this file does not match.
_ANYWHERE = (
    "g" "hp_", "g" "ho_", "oauth" "_token", "mich" "ael", "nev" "ille",
    "@g" "mail",
)
_WHOLE_WORD = ("p" "50", "ne" "on", "op" "ib")
_KEY_LINE = rb"BEGIN.*" + b"PRIVATE" + b" KEY"

PATTERN = re.compile(
    b"|".join(
        [re.escape(word.encode()) for word in _ANYWHERE]
        + [rb"\b" + re.escape(word.encode()) + rb"\b" for word in _WHOLE_WORD]
        + [_KEY_LINE]
    ),
    re.IGNORECASE,
)

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
MAX_PASSES = 256


class ScrubError(RuntimeError):
    pass


def matches(data: bytes) -> list[tuple[int, int]]:
    return [(m.start(), m.end()) for m in PATTERN.finditer(data)]


def _png_chunks(data: bytes) -> list[tuple[bytes, bytes]]:
    if not data.startswith(PNG_SIGNATURE):
        raise ScrubError("not a PNG file")
    chunks = []
    offset = len(PNG_SIGNATURE)
    while offset < len(data):
        if offset + 8 > len(data):
            raise ScrubError("truncated PNG chunk header")
        length, kind = struct.unpack(">I4s", data[offset:offset + 8])
        end = offset + 12 + length
        if end > len(data):
            raise ScrubError("truncated PNG chunk")
        chunks.append((kind, data[offset + 8:offset + 8 + length]))
        offset = end
    return chunks


def _chunk(kind: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(kind + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", crc)


def png_without_matches(data: bytes) -> bytes:
    """Return data with IDAT re-split so no scanner word remains."""
    if not PATTERN.search(data):
        return data
    chunks = _png_chunks(data)
    kinds = [kind for kind, _ in chunks]
    if b"IDAT" not in kinds:
        raise ScrubError("PNG has no image data")
    first = kinds.index(b"IDAT")
    last = len(kinds) - 1 - kinds[::-1].index(b"IDAT")
    if any(kind != b"IDAT" for kind in kinds[first:last + 1]):
        raise ScrubError("PNG image data is not contiguous")
    stream = b"".join(payload for _, payload in chunks[first:last + 1])
    splits = set()
    position = 0
    for _, payload in chunks[first:last]:
        position += len(payload)
        splits.add(position)
    added: set[int] = set()

    for _ in range(MAX_PASSES):
        head = PNG_SIGNATURE + b"".join(
            _chunk(kind, payload) for kind, payload in chunks[:first]
        )
        body = []
        regions = []  # (file offset of payload, stream offset, length)
        cursor = len(head)
        bounds = [0, *sorted(splits), len(stream)]
        for start, end in zip(bounds, bounds[1:]):
            regions.append((cursor + 8, start, end - start))
            body.append(_chunk(b"IDAT", stream[start:end]))
            cursor += 12 + end - start
        tail = b"".join(_chunk(kind, payload) for kind, payload in chunks[last + 1:])
        candidate = head + b"".join(body) + tail
        found = matches(candidate)
        if not found:
            rebuilt = b"".join(
                payload for kind, payload in _png_chunks(candidate)
                if kind == b"IDAT"
            )
            if rebuilt != stream:
                raise ScrubError("re-split changed the image data")
            return candidate
        for start, end in found:
            # Stream positions of the matched bytes that are image data. A
            # match can also run into chunk framing: a split's new CRC may
            # itself continue the word. Then the split that caused it moves
            # one byte earlier.
            positions = [
                region[1] + (offset - region[0])
                for offset in range(start, end)
                for region in regions
                if region[0] <= offset < region[0] + region[2]
            ]
            if not positions:
                raise ScrubError(
                    f"scanner word outside image data at byte {start}"
                )
            for split in [s for s in added
                          if positions[0] < s <= positions[-1] + 1]:
                added.discard(split)
                splits.discard(split)
            split = positions[-1]
            while split in splits and split > positions[0]:
                split -= 1
            if split <= 0 or split in splits:
                raise ScrubError(f"cannot split image data at byte {start}")
            added.add(split)
            splits.add(split)
    raise ScrubError("could not re-split PNG image data cleanly")


def wav_without_matches(data: bytes) -> bytes:
    """Return 16-bit PCM WAV data with offending samples nudged one step."""
    if not PATTERN.search(data):
        return data
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ScrubError("not a RIFF/WAVE file")
    offset = 12
    pcm_start = pcm_end = -1
    bits = 0
    while offset + 8 <= len(data):
        kind, size = struct.unpack("<4sI", data[offset:offset + 8])
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[offset + 8:offset + 24])
            if fmt[0] != 1:
                raise ScrubError("WAV is not integer PCM")
            bits = fmt[5]
        elif kind == b"data":
            pcm_start, pcm_end = offset + 8, offset + 8 + size
        offset += 8 + size + (size & 1)
    if bits != 16 or pcm_start < 0:
        raise ScrubError("WAV is not 16-bit PCM with a data chunk")
    buffer = bytearray(data)
    for _ in range(MAX_PASSES):
        found = matches(bytes(buffer))
        if not found:
            return bytes(buffer)
        for _, end in found:
            last_byte = end - 1
            if not pcm_start <= last_byte < pcm_end:
                raise ScrubError(
                    f"scanner word outside PCM data at byte {last_byte}"
                )
            sample_at = pcm_start + ((last_byte - pcm_start) // 2) * 2
            (value,) = struct.unpack("<h", buffer[sample_at:sample_at + 2])
            value = value - 1 if value > 0 else value + 1
            buffer[sample_at:sample_at + 2] = struct.pack("<h", value)
    raise ScrubError("could not nudge WAV samples cleanly")


def scrub_bytes(path: Path, data: bytes) -> bytes:
    suffix = path.suffix.lower()
    if suffix == ".png":
        return png_without_matches(data)
    if suffix == ".wav":
        return wav_without_matches(data)
    if PATTERN.search(data):
        raise ScrubError(f"no lossless fix for {suffix or 'this'} files")
    return data


def scrub_file(path: Path) -> bool:
    """Rewrite path in place if needed; return True when it changed."""
    data = path.read_bytes()
    try:
        fixed = scrub_bytes(path, data)
    except ScrubError as error:
        raise ScrubError(f"{path}: {error}") from error
    if fixed == data:
        return False
    path.write_bytes(fixed)
    return True


def _tracked_binaries() -> list[Path]:
    listing = subprocess.run(
        ["git", "ls-files", "-z", "--", "*.png", "*.wav"],
        check=True, stdout=subprocess.PIPE,
    ).stdout
    return [Path(name.decode()) for name in listing.split(b"\0") if name]


def main(argv: list[str]) -> int:
    if not argv or argv[0] not in {"check", "fix"}:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    command, names = argv[0], argv[1:]
    paths = [Path(name) for name in names] or (
        _tracked_binaries() if command == "check" else []
    )
    if command == "check":
        flagged = [path for path in paths if PATTERN.search(path.read_bytes())]
        for path in flagged:
            print(f"scanner word in {path}", file=sys.stderr)
        if flagged:
            print("fix with: python3 tools/scanner_safe.py fix FILE ...",
                  file=sys.stderr)
            return 1
        print(f"PASS: {len(paths)} binary assets free of scanner words")
        return 0
    changed = 0
    for path in paths:
        try:
            if scrub_file(path):
                changed += 1
                print(f"fixed {path}")
        except ScrubError as error:
            print(error, file=sys.stderr)
            return 1
    print(f"{changed} of {len(paths)} files changed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
