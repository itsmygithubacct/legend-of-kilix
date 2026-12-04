#!/usr/bin/env python3
"""Procedural HUD icons for Legend of Kilix.

Six 32x32 cells in one strip, authored here on 2026-12-04. The drawing is
fixed (seed 20261204 is recorded and unused: there is no random step). The
palette and the dark one-pixel outline follow the menu-icon strip. The
runtime file is the 32px strip; the master is that strip enlarged exactly
2x with nearest-neighbour sampling.
"""

from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image

SEED = 20261204
CELL = 32
CELLS = (
    "vitality",
    "sparks",
    "key",
    "charge",
    "beacon",
    "map",
)

OUTLINE = (26, 16, 12, 255)
BRASS_D = (92, 54, 26, 255)
BRASS = (196, 122, 48, 255)
BRASS_L = (232, 186, 104, 255)
EMBER_D = (154, 52, 28, 255)
EMBER = (231, 124, 41, 255)
EMBER_L = (255, 214, 130, 255)
CYAN_D = (18, 86, 104, 255)
CYAN = (78, 196, 206, 255)
CYAN_L = (186, 242, 236, 255)


def _blank() -> np.ndarray:
    return np.zeros((CELL, CELL, 4), dtype=np.uint8)


def _put(image: np.ndarray, x: int, y: int, color: tuple[int, int, int, int]) -> None:
    if 2 <= x < CELL - 2 and 2 <= y < CELL - 2:
        image[y, x] = color


def _rect(image: np.ndarray, x0: int, y0: int, x1: int, y1: int,
          color: tuple[int, int, int, int]) -> None:
    for y in range(y0, y1):
        for x in range(x0, x1):
            _put(image, x, y, color)


def _disc(image: np.ndarray, cx: int, cy: int, radius: float,
          color: tuple[int, int, int, int]) -> None:
    r2 = radius * radius
    reach = int(radius) + 1
    for y in range(cy - reach, cy + reach + 1):
        for x in range(cx - reach, cx + reach + 1):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r2:
                _put(image, x, y, color)


def _outline(image: np.ndarray) -> None:
    """One dark pixel around every opaque run, staying inside the padding."""
    alpha = image[:, :, 3] > 0
    grown = alpha.copy()
    grown[1:, :] |= alpha[:-1, :]
    grown[:-1, :] |= alpha[1:, :]
    grown[:, 1:] |= alpha[:, :-1]
    grown[:, :-1] |= alpha[:, 1:]
    edge = grown & ~alpha
    ys, xs = np.nonzero(edge)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if 2 <= x < CELL - 2 and 2 <= y < CELL - 2:
            image[y, x] = OUTLINE


def vitality() -> np.ndarray:
    """A brass cup holding one ember flame. Not a heart."""
    image = _blank()
    _rect(image, 9, 20, 23, 24, BRASS_D)
    _rect(image, 8, 18, 24, 21, BRASS)
    _rect(image, 10, 18, 22, 20, BRASS_L)
    _rect(image, 11, 24, 21, 26, BRASS_D)
    _rect(image, 14, 26, 18, 28, BRASS)
    _disc(image, 16, 15, 5.2, EMBER_D)
    _disc(image, 16, 14, 3.4, EMBER)
    _disc(image, 15, 12, 2.1, EMBER_L)
    _put(image, 16, 9, EMBER_L)
    _put(image, 15, 10, CYAN_L)
    _put(image, 16, 10, CYAN)
    _outline(image)
    return image


def sparks() -> np.ndarray:
    """A cut ember crystal in a brass setting."""
    image = _blank()
    for y in range(8, 24):
        half = 7 - abs(y - 15)
        _rect(image, 16 - half, y, 16 + half, y + 1, EMBER_D)
    for y in range(10, 20):
        half = 4 - abs(y - 15) // 2
        _rect(image, 16 - half, y, 16 + half, y + 1, EMBER)
    _rect(image, 14, 11, 17, 14, EMBER_L)
    _rect(image, 12, 12, 14, 16, CYAN)
    _rect(image, 11, 13, 13, 15, CYAN_L)
    _rect(image, 10, 23, 22, 26, BRASS_D)
    _rect(image, 12, 22, 20, 24, BRASS)
    _rect(image, 14, 22, 18, 23, BRASS_L)
    _outline(image)
    return image


def key() -> np.ndarray:
    """A brass circuit wafer: square bow, shaft, two square teeth."""
    image = _blank()
    _rect(image, 6, 8, 16, 18, BRASS)
    _rect(image, 8, 10, 14, 16, BRASS_L)
    _rect(image, 10, 12, 13, 15, CYAN_D)
    _rect(image, 11, 13, 12, 14, CYAN_L)
    _rect(image, 15, 12, 26, 16, BRASS_D)
    _rect(image, 16, 12, 25, 15, BRASS)
    _rect(image, 20, 16, 23, 22, BRASS)
    _rect(image, 24, 16, 26, 20, BRASS_L)
    _outline(image)
    return image


def charge() -> np.ndarray:
    """A brass charge cell with a cyan window."""
    image = _blank()
    _rect(image, 12, 6, 20, 9, BRASS_L)
    _rect(image, 11, 9, 21, 26, BRASS_D)
    _rect(image, 12, 10, 20, 25, BRASS)
    _rect(image, 14, 12, 18, 22, CYAN_D)
    _rect(image, 15, 13, 17, 20, CYAN)
    _rect(image, 15, 14, 16, 16, CYAN_L)
    _rect(image, 13, 25, 19, 27, BRASS_D)
    _outline(image)
    return image


def beacon() -> np.ndarray:
    """A short relay post with a flame, the current-room mark."""
    image = _blank()
    _rect(image, 14, 14, 18, 26, BRASS_D)
    _rect(image, 15, 15, 17, 25, BRASS)
    _rect(image, 10, 25, 22, 28, BRASS_D)
    _rect(image, 12, 24, 20, 26, BRASS)
    _disc(image, 16, 11, 4.2, EMBER_D)
    _disc(image, 16, 10, 2.6, EMBER)
    _put(image, 16, 8, EMBER_L)
    _put(image, 15, 9, CYAN)
    _outline(image)
    return image


def map_mark() -> np.ndarray:
    """A brass diamond marker with a cyan centre. The room-name hint."""
    image = _blank()
    for y in range(6, 22):
        half = 8 - abs(y - 13)
        if half < 1:
            continue
        _rect(image, 16 - half, y, 16 + half, y + 1, BRASS_D)
    for y in range(8, 19):
        half = 5 - abs(y - 13) // 2
        if half < 1:
            continue
        _rect(image, 16 - half, y, 16 + half, y + 1, BRASS)
    _disc(image, 16, 12, 2.2, CYAN)
    _put(image, 16, 12, CYAN_L)
    _rect(image, 15, 21, 17, 27, BRASS_D)
    _outline(image)
    return image


PAINTERS = (vitality, sparks, key, charge, beacon, map_mark)


def strip() -> np.ndarray:
    image = np.zeros((CELL, CELL * len(CELLS), 4), dtype=np.uint8)
    for index, painter in enumerate(PAINTERS):
        image[:, index * CELL:(index + 1) * CELL] = painter()
    # Transparent pixels carry no colour.
    image[image[:, :, 3] == 0, :3] = 0
    return image


def master_of(runtime: np.ndarray) -> np.ndarray:
    return np.repeat(np.repeat(runtime, 2, axis=0), 2, axis=1)


def write(directory: Path) -> None:
    directory.mkdir(parents=True, exist_ok=True)
    runtime = strip()
    Image.fromarray(runtime, "RGBA").save(directory / "hud-icons.png")
    Image.fromarray(master_of(runtime), "RGBA").save(
        directory / "hud-icons-master.png")


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    write(root / "assets" / "graphics" / "ui")


if __name__ == "__main__":
    main()
