"""Compare the packed 2.5 m support against a 0.5 m export in Oldedalen.

This is a reconstruction test, not independent ground truth. The two
exports share source surveys. Run at the repo root after outcrop.py.
"""

import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from outcrop import coast, page, read, root, sites
from scipy import ndimage as ndi

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "plots"))
from contours import fields

east, north, z0, _ = sites["olden"]
windows = [
    ("sandnes", 6100, 7550, 700, 700),
    ("brynestad", 5600, 11350, 450, 600),
    ("shore", 6400, 5500, 300, 350),
    ("west", -4300, 13650, 400, 600),
    ("bank", 4200, 4900, 700, 1050),
]


def read_pages(asset):
    return np.frombuffer(subprocess.check_output(["zstd", "-qdc", asset]), dtype=page)


def normals(z):
    y, x = np.gradient(z, 2.5)
    return np.stack([-x, -y, np.ones_like(z)], -1) / np.sqrt(1 + x * x + y * y)[..., None]


def pit_mask(x, y, pits):
    selected = np.zeros(x.shape, bool)
    for edges in pits:
        if np.any((x.max(), y.max()) < edges.min(axis=(0, 1))) or np.any(
            (x.min(), y.min()) > edges.max(axis=(0, 1))
        ):
            continue
        inside = np.zeros_like(selected)
        for (u, v), (s, t) in edges:
            if v != t:
                inside ^= ((v > y) != (t > y)) & (x < (s - u) * (y - v) / (t - v) + u)
        selected |= inside
    return selected


def directory(asset):
    pages = read_pages(asset)
    lookup = np.zeros(1024**2, np.int32)
    lookup[pages["key"]] = np.arange(len(pages)) + 1
    data = np.vstack([np.zeros((1, 16, 16), np.uint16), pages["data"]])
    return lookup, data


def compare(window, base, roads, pits, variants):
    name, x0, y0, width, height = window
    z = read("check-" + name, east + x0, north + y0, z0, width, height, 0.5)[::5, ::5]
    z = coast(z, x0, y0, 2.5)
    y, x = np.indices(z.shape, dtype=np.float32) * 2.5
    x += x0
    y += y0
    i, j = x / 10 + 2048, y / 10 + 2048
    code = (j // 4 * 1024 + i // 4).astype(int)
    block = base[int(j.min()) : int(j.max() + 2), int(i.min()) : int(i.max() + 2)]
    plane = ndi.map_coordinates(
        block.astype(float) / 16.0 - 128, [j - j.min(), i - i.min()], order=1
    )
    if name == "bank":
        mask = (x >= 4390) & (x <= 4730) & (y >= 5130) & (y <= 5750)
    else:
        mask = pit_mask(x, y, pits)
    mask &= (plane > 1) & (~np.isin(code, roads)) & ((x % 10 != 0) | (y % 10 != 0))
    if not mask.any():
        raise ValueError(f"{name}: no valid stations")
    top = normals(z)
    for label, (lookup, data) in variants:
        u = data[lookup[code], (4 * j).astype(int) % 16, (4 * i).astype(int) % 16]
        fine = plane + (u.view("i2") >> 4) / 128 * ((u & 15).astype("f") / 15)
        angle = np.degrees(np.arccos(np.clip((top * normals(fine)).sum(-1), -1, 1)))[mask]
        dz = np.percentile(np.abs(z - fine)[mask], [50, 95])
        da = np.percentile(angle, [50, 95])
        coverage = ((u & 15) > 0)[mask].mean()
        print(
            f"{name:10} {label:8} {mask.sum():6d} {coverage:7.2%}   "
            f"{dz[0]:5.2f} {dz[1]:5.2f}   {da[0]:5.2f} {da[1]:5.2f}"
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--archive", type=Path, default=Path(".cache/lanes/4651_Stryn.zip"))
    args = parser.parse_args()
    root.mkdir(exist_ok=True, parents=True)
    pits = [
        np.array(edges) / 100 - [east, north] for _, edges in fields(args.archive, b"Steinbrudd")
    ]
    base = np.memmap(".cache/lanes/olden.base", mode="r", dtype="<u2", shape=(4096, 4096))
    roads = read_pages("assets/olden.grade.zst")["key"]
    variants = []
    if args.previous:
        variants.append(("previous", directory(args.previous)))
    variants.append(("current", directory("assets/olden.crag.zst")))
    print("sample     variant   count   cover   dz50  dz95    a50   a95")
    for window in windows:
        compare(window, base, roads, pits, variants)


if __name__ == "__main__":
    main()
