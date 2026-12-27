"""Generate two original VIC-II pictures in cell order for intro.asm."""
import math
import random
from pathlib import Path

rng = random.Random(64)
sunset = bytearray(8000)
terrain = bytearray(8000)
colors = bytearray(3072)


def plot(data, x, y, value, size):
    if 0 <= x < 320 and 0 <= y < 200:
        offset = 320 * (y // 8) + (x // 8) * 8 + y % 8
        shift = 8 - size - x % 8
        mask = ((1 << size) - 1) << shift
        data[offset] = (data[offset] & ~mask) | (value << shift)


for cell in range(1000):
    row = cell // 40
    colors[cell] = 0x64 if row < 15 else 0x6e
    colors[1024 + cell] = 0xf0 if row < 9 else 0x30 if row < 18 else 0xe0
    colors[2048 + cell] = [1, 7, 10, 8, 2][min(4, max(0, (row - 4) // 2))]

# Banded solar disk above dark ridges and a broken reflection.
for x in range(0, 320, 2):
    ridge = int(95 + 11*math.sin(x/28) + 5*math.cos(x/11) + rng.randrange(4))
    for y in range(200):
        ink = 0 if y < 44 else 1 if y < 74 else 2
        if (x-160)**2 + (y-77)**2 < 49**2:
            if y < 68 or y % 8 >= (y-60)//12:
                ink = 3
        elif y < 56 and rng.random() < .008:
            ink = 3
        if y >= ridge:
            ink = 0
        if y >= 120:
            ink = rng.choice([0, 0, 1, 2]) if y % 4 == 0 else 0
            if abs(x-160) < 13 + (y-120)*.3 + rng.randrange(20) and y % 5 < 2:
                ink = rng.choice([0, 2, 3])
        plot(sunset, x, y, ink, 2)

# A perspective wire landscape with hidden lines removed, one dot per bit.
for _ in range(240):
    plot(terrain, rng.randrange(320), rng.randrange(90), 1, 1)
for x in range(320):
    horizon = 200
    for z in range(1, 81):
        t = 1 + z/12
        u = (x-160)*t/40
        y = int(61 + (159 + 43*math.sin(u+z/6) + 24*math.cos(2*u-z/8))/t)
        if y < horizon:
            for v in range(y, horizon):
                plot(terrain, x, v, int(v == y or abs(u-round(u)) < t/80), 1)
            horizon = y

Path("colors.bin").write_bytes(colors)
Path("sunset.bin").write_bytes(sunset)
Path("terrain.bin").write_bytes(terrain)
