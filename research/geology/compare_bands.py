"""Evaluate runtime terrain against a separate export of the same elevation service."""

import argparse
import subprocess as sp
from pathlib import Path

import bands
import numpy as np
import outcrop
from scipy import ndimage

checksites = [
    ("fjord", "massif", 4580, -14930),
    ("fjord", "knoll", 4990, -15900),
    ("fjord", "slip", 2140, -17040),
    ("olden", "esk", 12020, -1500),
    ("olden", "overlook", -5600, 1770),
    ("olden", "strand", -6730, 500),
]


def plane(z, pitch):
    gy, gx = np.gradient(z, pitch)
    n = np.dstack([-gx, -gy, np.ones_like(z)])
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def difference(obs, ref):
    angle = np.rad2deg(np.arccos(np.clip(np.einsum("ijk,ijk->ij", obs, ref), -1, 1)))
    return np.percentile(angle[3:-3, 3:-3], [50, 95])


def run(root):
    outcrop.root = bands.CACHE
    for name, label, x, y in checksites:
        east, north, offset, _ = outcrop.sites[name]
        h = outcrop.read(label, east + x - 360, north + y - 360, offset, 720.5, 720.5, 0.5)
        h = outcrop.coast(h, x - 360, y - 360, 0.5)
        f = sp.check_output([root / "band-grid", f"assets/{name}.efh", str(x), str(y)])
        clips = np.frombuffer(f, "<f4").reshape((2, 289, 289))
        for index, z in enumerate(clips):
            raw = h[::5, ::5]
            # Do not let shared, fixed anchors dilute the height measurement.
            dy, dx = np.indices(z.shape)
            m = (dy % 4 != 0) | (dx % 4 != 0)
            dist = np.percentile(np.abs(z - raw)[m], [50, 95])
            angle = difference(plane(z, 2.5), plane(raw, 2.5))
            broad = difference(
                plane(ndimage.gaussian_filter(z, 2.0), 2.5),
                plane(ndimage.gaussian_filter(h, 10.0)[::5, ::5], 2.5),
            )
            print(
                label,
                ["coded", "prior"][index],
                *(f"{q:.3f}" for q in np.r_[dist, angle, broad]),
                flush=True,
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    run(args.build)
