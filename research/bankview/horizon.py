"""Offline geometry control using a wider Kartverket elevation survey.

Place 40 m samples on the 10 m game lattice. Keep the existing 10 m data where
available, before the artificial island taper. Write a temporary R16 field only.
"""
from pathlib import Path
import numpy as np
import tifffile


CACHE = Path(".cache/bankview")


def distant():
    # PixelIsArea. The first sample centre in the south is E346420 N6874020.
    heights = tifffile.imread(CACHE / "far.tif")[::-1]
    if heights.shape != (2048, 2048):
        raise ValueError("Unexpected coarse height dimensions")
    return np.where((heights > 0) & (heights <= 2700), heights, 0).astype("f")


def build():
    coarse = distant()
    full = np.memmap(CACHE / "relief.f32", "<f4", mode="r", shape=(4096, 4096))
    side = 4 * len(coarse)
    target = np.memmap(CACHE / "wide.r16", "<u2", mode="w+", shape=(side, side))
    # Field's SW game vertex is E346400 N6874000. Survey centres are
    # shifted east and north by 20 m. Clamp the outer half pixel.
    t = np.clip((np.arange(side) - 2) * 0.25, 0, len(coarse) - 1)
    i = np.minimum(np.floor(t).astype(int), len(coarse) - 2)
    a = (t - i).astype("f")
    west, south = (399960 - 346400) // 10, (6874520 - 6874000) // 10
    k = np.arange(side - west)
    x = np.minimum(k, len(full) - 1 - k)
    for j in range(side):
        row = (1 - a[j]) * coarse[i[j]] + a[j] * coarse[i[j] + 1]
        z = (1 - a) * row[i] + a * row[i + 1]
        v = j - south
        if 0 <= v < len(full):
            # Crossfade the two surveys over 500 m at the outer edge only.
            w = np.minimum(x, min(v, len(full) - 1 - v)).clip(0, 50).astype("f") / 50
            w *= w * (3 - 2 * w)
            z[west:] += w * (full[v, :len(k)] - z[west:])
        # Same 2.5 m vertical datum correction and R16 storage as the game.
        target[j] = np.rint((z + 125.5) * 16).clip(0, 65535)
    target.flush()


if __name__ == "__main__":
    build()
