#!/usr/bin/env python3
"""Draws the textures of the sample projects. Needs nothing but python.

Run it from the root of the repo: python3 tools/make_textures.py
"""
import random
import struct
import zlib

SIZE = 128


def save(path, pixel):
    rows = b"".join(
        b"\0" + bytes(max(0, min(255, round(c))) for x in range(SIZE) for c in pixel(x, y)) for y in range(SIZE)
    )

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def noise(cell, seed):
    """Smooth noise from 0 to 1 that repeats at the edges."""
    rng = random.Random(seed)
    n = SIZE // cell
    grid = [[rng.random() for _ in range(n)] for _ in range(n)]

    def at(x, y):
        gx, gy = x / cell, y / cell
        ix, iy = int(gx), int(gy)
        fx, fy = (t * t * (3 - 2 * t) for t in (gx - ix, gy - iy))
        a, b = grid[iy % n][ix % n], grid[iy % n][(ix + 1) % n]
        c, d = grid[(iy + 1) % n][ix % n], grid[(iy + 1) % n][(ix + 1) % n]
        return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy

    return at


coarse, fine, grain = noise(32, 1), noise(8, 2), noise(2, 3)


def shade(color, amount):
    return [c * amount for c in color]


def bricks(x, y):
    row = y // 32
    along = (x + (row % 2) * 32) % SIZE
    if y % 32 < 3 or along % 64 < 3:
        return shade((176, 168, 158), 0.85 + 0.2 * grain(x, y))
    tint = random.Random(row * 7 + along // 64).uniform(0.85, 1.1)
    return shade((178, 88, 62), tint * (0.8 + 0.25 * fine(x, y) + 0.12 * grain(x, y)))


def planks(x, y):
    board = y // 32
    if y % 32 < 2:
        return 70, 44, 24
    tint = random.Random(board + 40).uniform(0.88, 1.1)
    streak = fine(x // 4 % SIZE, (y * 3 + board * 11) % SIZE)
    nail = min((x - 8) ** 2, (x - 120) ** 2) + (y % 32 - 16) ** 2 < 6
    return (60, 52, 48) if nail else shade((196, 142, 84), tint * (0.78 + 0.3 * streak + 0.06 * grain(x, y)))


def tiles(x, y):
    if x % 64 < 2 or y % 64 < 2:
        return 118, 122, 130
    light = 1.0 if (x // 64 + y // 64) % 2 else 0.9
    return shade((206, 210, 218), light * (0.9 + 0.12 * coarse(x, y) + 0.05 * grain(x, y)))


for project in ("sandbox", "coins"):
    for draw in (bricks, planks, tiles):
        save(f"projects/{project}/textures/{draw.__name__}.png", draw)
