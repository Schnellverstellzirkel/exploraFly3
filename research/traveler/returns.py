"""Reduce USGS 3DEP LAS returns to co-registered metre cells, offline only.

python returns.py /path/to/tiles /path/to/cache [--check]
Names may include the USGS prefix. For --check reserve entire outgoing
pulses, including all their secondary echoes, before solving the surface.
"""

import argparse
from pathlib import Path

import laspy
import numpy as np
from kerdata import across, along, start
from scipy import ndimage as nd

TILES = (
    "890135",
    "890150",
    "890165",
    "905120",
    "905135",
    "905150",
    "905165",
    "905180",
    "920120",
    "920135",
    "920150",
    "920165",
    "920180",
    "935135",
    "935150",
    "935165",
)
WEST, SOUTH, N = -2048, -1024, 4096
DATUM = 479.52496


def collect(directory, names, check):
    n = N * N
    total = np.zeros(n, np.float32)
    count = np.zeros(n, np.uint16)
    water = np.zeros(n, np.uint16)
    decks = []
    top = np.full(n, -np.inf, np.float32)
    single = np.zeros(n, np.uint16)
    multiple = np.zeros(n, np.uint16)
    validation = np.full(n, -np.inf, np.float32)
    for name in names:
        (tile,) = directory.glob("*" + name + ".laz")
        with laspy.open(tile) as f:
            # One million points limits peak RAM regardless of file size.
            for pts in f.chunk_iterator(1000000):
                dx, dy = pts.x - start[0], pts.y - start[1]
                x = np.floor(dx * across[0] + dy * across[1] - WEST).astype(np.int32)
                y = np.floor(dx * along[0] + dy * along[1] - SOUTH).astype(np.int32)
                h = (pts.z - DATUM).astype(np.float32)
                cls = pts.classification
                valid = (
                    (x >= 0)
                    & (x < N)
                    & (y >= 0)
                    & (y < N)
                    & (pts.withheld == 0)
                    & (h > -190)
                    & (h < 250)
                )
                first = (pts.return_number == 1) & (cls == 1)
                k = y * N + x
                if check:
                    # All returns of a pulse carry the same GPS timestamp.
                    withheld = np.remainder(np.rint(pts.gps_time * 1e6).astype(np.int64), 7) == 0
                    test = (
                        valid
                        & withheld
                        & (pts.return_number == 1)
                        & ((cls == 1) | (cls == 2) | (cls == 9))
                    )
                    np.maximum.at(validation, k[test], h[test])
                    valid &= ~withheld
                water_hit = valid & (cls == 9)
                deck = valid & (cls == 17)
                if np.any(deck):
                    ptsx = dx[deck] * across[0] + dy[deck] * across[1]
                    ptsy = dx[deck] * along[0] + dy[deck] * along[1]
                    decks.append(np.column_stack([ptsx, ptsy, h[deck]]).astype("<f4"))
                np.add.at(water, k[water_hit], 1)
                land = valid & ((cls == 2) | (cls == 9))
                np.add.at(total, k[land], h[land])
                np.add.at(count, k[land], 1)
                obj = first & valid
                np.maximum.at(top, k[obj], h[obj])
                np.add.at(single, k[obj & (pts.number_of_returns == 1)], 1)
                np.add.at(multiple, k[obj & (pts.number_of_returns > 1)], 1)
        print(name, flush=True)
    data = {
        key: value.reshape(N, N)
        for key, value in {
            "total": total,
            "count": count,
            "top": top,
            "water": water,
            "single": single,
            "multiple": multiple,
            "validation": validation,
        }.items()
    }
    data["decks"] = np.vstack(decks) if decks else np.empty((0, 3), dtype="<f4")
    return data


def ground(total, count):
    # First supported scale from measured soil and water. An empty cell in
    # a tree crown generally needs a few metres. A hangar may need 40 m.
    known = count > 0
    z = np.where(known, total / np.maximum(count, 1), 0).astype(np.float32)
    for size in (3, 7, 17, 41, 101, 201):
        n = nd.uniform_filter(count, size, output=np.float32, mode="constant")
        h = nd.uniform_filter(total, size, mode="constant")
        fill = ~known & (n * size**2 >= 3.5)
        z[fill] = h[fill] / n[fill]
        known |= fill
    return np.where(known, z, np.nan)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tiles", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    data = collect(args.tiles, TILES, args.check)
    z = ground(data.pop("total"), data.pop("count"))
    for key, array in data.items():
        np.save(args.out / key, array)
    np.save(args.out / "ground", z)
    print(
        "Measured returns",
        (data["single"].sum(), data["multiple"].sum()),
        "check cells",
        np.isfinite(data["validation"]).sum(),
    )


if __name__ == "__main__":
    main()
