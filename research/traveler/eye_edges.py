"""Measure the rigid overhead case and instrument shelf from visible edge normals."""

import argparse
import re
from pathlib import Path

import eye_survey as survey
import numpy as np
from scipy.ndimage import gaussian_filter1d

from research.traveler import brow, cabin, contours


def guides():
    # Nominal housing in the survey frame, before the hardware refit.
    def at(x, y, z):
        return np.array([(x - 960) / 1575 * z, (y - 540) / 1575 * z, z])

    top = at(1678, 78, 0.683)
    base = at(1711, 283, 0.675)
    back = at(1597, 140, 0.757) - top
    lip = np.stack(
        [
            at(1711, 350, 0.722),
            at(1734, 354, 0.708),
            at(1805, 335, 0.681),
            at(1873, 311, 0.662),
        ]
    )
    # Gradient sign and clear intervals avoid the moving card, rivets
    # and intersections with the edge of another part of the assembly.
    yield -1, np.linspace(top + back, top, 19), slice(3, 17, 2)
    yield 1, np.linspace(top, base, 33), slice(5, 30, 2)
    yield -1, np.linspace(base + back, base, 23), slice(3, 20, 2)
    yield 1, brow.subdivision(lip, np.linspace(0, 1, 39)), slice(6, 29, 2)
    yield (
        -1,
        np.linspace(at(1880, 71, 0.658), at(1919, 276, 0.650), 41),
        slice(3, 36, 2),
    )


def strip(seed, p):
    q = survey.project(seed, p)
    normal = np.gradient(q, axis=1)[:, :, ::-1] * [-1, 1]
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    return q - 0.5, normal


def case(movie, seed):
    signs, xyz, uv, normals = [], [], [], []
    for sign, p, take in guides():
        q, r = strip(seed, p)
        signs.extend([sign] * len(p[take]))
        xyz.append(p[take])
        uv.append(q[:, take])
        normals.append(r[:, take])
    normal = np.hstack(normals)
    across = np.arange(-22, 23)
    y = brow.sample(movie, 118, np.hstack(uv), normal, across)
    sign = np.array(signs)
    derivative = gaussian_filter1d(y.astype("f"), 1.35, order=1, axis=-1)
    response = sign[None, :, None] * derivative * np.exp(-0.4 * (across / 17) ** 2)
    d, score = contours.peak(response, across[0])
    centre = np.rint(d).astype(int) - across[0]

    def at(j):
        col = np.clip(centre + j, 0, len(across) - 1)
        return np.take_along_axis(y, col[..., None], axis=-1)[..., 0]

    ok = (
        (abs(d) < 16)
        & (score > 5)
        & (at(-5) > 0)
        & (at(5) > 0)
        & (at(sign * 5) > 108)
        & (at(-sign * 4) < 125)
    )
    return {
        "case": np.vstack(xyz),
        "case_normal": normal,
        "case_edge": np.where(ok, d, np.nan),
    }


def shelf(movie, seed, source):
    block = source.read_text().split("constexpr V3 brow[]{")[1].split("};")[0]
    rail = np.stack(
        [np.fromstring(line, sep=",") for line in re.findall(r"\{([^{}]*)\}", block)]
    )
    p = brow.subdivision(rail, brow.along)[:, [0, 2, 1]] * [1, -1, 1]
    q, r = strip(seed, p)
    take = slice(24, 245, 4)
    d = brow.edges(brow.sample(movie, 118, q[:, take], r[:, take]))
    return {"shelf": p[take], "shelf_normal": r[:, take], "shelf_edge": d[:, :, 1]}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("movie", "seed", "output"):
        parser.add_argument(key, type=Path)
    parser.add_argument("--source", type=Path, default=Path("engine/traveler.cpp"))
    args = parser.parse_args()
    seed = np.fromfile(args.seed, dtype="<f4").astype(float).reshape(cabin.N, 16)
    data = case(args.movie, seed) | shelf(args.movie, seed, args.source)
    np.savez(args.output, **data)
    for key in ("case", "shelf"):
        print(key, np.isfinite(data[key + "_edge"]).sum(), "edge offsets")
