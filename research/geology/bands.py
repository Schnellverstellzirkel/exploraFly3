"""Prepare constrained ground samples on the 2.5 m grid of both islands.

Run from repository root after the base and earthwork builds. See bands.md.
"""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import outcrop

SIDE = 4096
STEP = 512
HALO = 8
CACHE = Path(".cache/relief/bands")
DTYPE = np.dtype([("key", "<u4"), ("base", "<u2", (4,)), ("target", "<i2", (15,))])
POSITIONS = (
    [(x, 0) for x in range(1, 4)]
    + [(0, y) for y in range(1, 4)]
    + [(x, y) for y in range(1, 4) for x in range(1, 4)]
)


def substrate(region):
    source = Path(".cache/lanes") / (region + ".base")
    heights = np.memmap(source, mode="r", dtype="<u2", shape=(SIDE, SIDE))
    water = np.memmap(source, mode="r", dtype="u1", shape=heights.shape, offset=SIDE * SIDE * 2)
    blocked = (water != 0) | (heights <= 2048 + 24)
    vacant = np.ones((1024, 1024), bool)
    for layer in ("grade", "crag"):
        records = np.frombuffer(
            subprocess.check_output(["zstd", "-qdc", f"assets/{region}.{layer}.zst"]),
            dtype=outcrop.page,
        )
        vacant.flat[records["key"]] = False
        if layer == "grade":
            # Never amend a cell touched by a road's moved control point.
            i, j = 4 * (records["key"] % 1024), 4 * (records["key"] // 1024)
            for x in range(4):
                for y in range(4):
                    blocked[j + y, i + x] |= records["data"][:, 4 * y, 4 * x] != 0
    return heights, blocked, vacant


def window(region, i, j):
    east, north, offset, _ = outcrop.sites[region]
    x, y = 10 * (i - HALO - 2048), 10 * (j - HALO - 2048)
    width = 10 * (STEP + 2 * HALO) + 2.5
    # Keep a consistent grid and interpolation kernel at every tile boundary.
    label = f"{region}{STEP}_{i // STEP}_{j // STEP}"
    h = outcrop.read(label, east + x, north + y, offset, width, width, 2.5)
    w = 4 * HALO
    size = 4 * STEP + 1
    nx = size - int(i + STEP == SIDE)
    ny = size - int(j + STEP == SIDE)
    a = outcrop.coast(h[w : w + ny, w : w + nx], x + 10 * HALO, y + 10 * HALO, 2.5)
    # The outermost cells are below sea level.
    return np.pad(a, ((0, size - ny), (0, size - nx)), constant_values=-112.0)


def sample(region, base, blocked, vacant, i, j):
    # Filter no-data excursions before generating any code vectors.
    region_slice = np.s_[j : j + STEP, i : i + STEP]
    if np.all(blocked[region_slice]):
        return None
    h = window(region, i, j)
    pad = ((0, int(j + STEP == SIDE)), (0, int(i + STEP == SIDE)))
    support = np.s_[j : j + STEP + 1, i : i + STEP + 1]
    bank = np.pad(base[support], pad)
    fine = h[::4, ::4]
    valid = ~np.pad(blocked[support], pad, constant_values=True)
    valid &= np.abs(bank.astype(np.float32) / 16 - 128 - fine) < 8.0
    keep = valid[1:, 1:] & valid[1:, :-1] & valid[:-1, 1:] & valid[:-1, :-1]
    land = vacant[j // 4 : (j + STEP) // 4, i // 4 : (i + STEP) // 4]
    keep &= land.repeat(4, 0).repeat(4, 1)
    y, x = np.nonzero(keep)
    data = np.empty(x.size, dtype=DTYPE)
    data["key"] = (y + j) * SIDE + (x + i)
    r = np.array([fine[y, x], fine[y, x + 1], fine[y + 1, x], fine[y + 1, x + 1]])
    data["base"] = np.array([bank[y, x], bank[y, x + 1], bank[y + 1, x], bank[y + 1, x + 1]]).T
    b = data["base"].T.astype(np.int32) * 8
    good = np.ones(x.size, bool)
    for k, (u, v) in enumerate(POSITIONS):
        # The LSB of a residual is 1/128 m. Evaluate the permitted interval
        # at the exact same integer phases on the host. A point on a shared
        # edge can rely only on its two endpoints.
        w = np.array([(4 - u) * (4 - v), u * (4 - v), (4 - u) * v, u * v])[:, None]
        centre = (w.astype("f") * r).sum(axis=0) / 16
        error = h[4 * y + v, 4 * x + u] - centre
        good &= np.abs(error) < 160
        a = b[w[:, 0] > 0, :]
        origin = (w * b).sum(axis=0)
        lo = np.maximum(-2048, a.min(axis=0) - origin // 16)
        hi = np.minimum(2047, a.max(axis=0) - (origin + 15) // 16)
        data["target"][:, k] = np.clip(np.rint(error * 128), lo, hi)
    return data[good]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=CACHE)
    parser.add_argument("--region", choices=outcrop.sites)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    CACHE.mkdir(exist_ok=True, parents=True)
    outcrop.root = CACHE
    for region in [args.region] if args.region else outcrop.sites:
        base, blocked, vacant = substrate(region)
        count = 0
        with (args.out / (region + ".samples")).open("wb") as stream:
            for j in range(0, SIDE, STEP):
                for i in range(0, SIDE, STEP):
                    row = sample(region, base, blocked, vacant, i, j)
                    if row is not None:
                        count += len(row)
                        row.tofile(stream)
                print(region, j, count, flush=True)


if __name__ == "__main__":
    main()
