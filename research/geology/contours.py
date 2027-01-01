"""Compare projected rock gradients with ground-survey residuals at equal surface spans.

Run at the repository root. See contours.md and assets/SOURCES.md for the source
terms of the Kartverket terrain model. This is a geometric test, not a dip survey.
"""

import argparse
from pathlib import Path
from subprocess import check_output

import bands
import numpy as np
import outcrop
from compare_bands import checksites
from scipy import ndimage as ndi

cases = checksites + [("olden", "hovenside", 6840, 13260)]


def load(name, case, x, y):
    east, north, h0, _ = outcrop.sites[name]
    if case == "hovenside":
        return outcrop.read(case, east + x - 512, north + y - 512, h0, 1024.0, 1024.0, 0.5)
    return outcrop.read(case, east + x - 360, north + y - 360, h0, 720.5, 720.5, 0.5)


def norm(x):
    return np.sqrt((x * x).sum(-1))


def unit(x):
    return x / np.maximum(norm(x)[..., None], 1.0e-6)


def chord(z, p, samples, seed=10):
    gz = ndi.gaussian_filter(z, 3.8 * p)
    v, u = np.gradient(gz, 0.5)
    n = unit(np.stack((-u, -v, np.ones_like(u)), axis=-1))
    count = z.shape[0]
    rng = np.random.default_rng(seed)
    y, x = rng.integers(80, count - 80, size=(2, samples))
    x0 = n[y, x]
    a = unit(np.cross([0, 0, 1.0], x0))
    b = np.cross(a, x0)

    # Central differences span 2p along the tangent, then four times that
    # span to remove broad tilt. The horizontal runs differ with inclination.
    def d(t, sz):
        dy = t[:, 1] * sz * 2
        dx = t[:, 0] * sz * 2

        def get(r):
            return ndi.map_coordinates(z, [y + r * dy, x + r * dx], order=1, mode="nearest")

        return (get(1) - get(-1)) / (2 * sz)

    def residual(t):
        return (d(t, p) - d(t, 4 * p)) * x0[:, 2]

    dz = np.stack([residual(a), residual(b)], axis=1)
    return x0, dz, a, b, z[y, x]


def variance():
    packed = check_output(["zstd", "-qdc", "assets/strata.mat.zst"])
    off = 0
    var = []
    for i in range(6):
        dim = 1024 >> i
        n = dim**2
        f = np.frombuffer(packed, offset=off, dtype=np.uint8, count=n * 4).reshape(-1, 4)[:, :2]
        var.append(np.var(f / 127.5, axis=0))
        off += n * 4
    return np.array(var)


def frames():
    g = np.array([-0.611, 0.715, 0.34])
    u = np.array([0.139173101, 0.990268069, 0.052407779])
    v = np.array([-0.933580426, -0.358367950, 0.140540835])
    side = unit(np.cross(g, [1, 0, 0]))
    old = (np.cross(side, unit(g)), side, unit(g))
    s = unit(np.cross(u, v))
    y = unit(np.cross(g, s))
    side = unit(y + unit(u))
    return np.stack((old, (s, y, np.cross(s, y)), (s, side, np.cross(s, side))))


def observed_gradients(terrain, band):
    n, r, a, b, h = terrain
    length = norm(r)
    mask = (length > 0.008) & (length < 1.2) & (h > 55)
    u = unit(r)
    grad = u[:, 0:1] * a + u[:, 1:2] * b
    tx, ty = band
    selection = (n[:, 2] > 0.15) & (n[:, 2] < 0.96) & mask
    i = np.flatnonzero(selection)
    return n[i], grad[i], tx, ty


def predict(data, rotations):
    n, grad, tx, ty = data
    # Give a level meadow zero weight in the cliff estimate.
    d = 1.0 - n[:, 2] ** 2
    result = []
    for rot in rotations:
        N = n @ rot.T
        # foliation() takes L2-normalized weights. Assume the three phase
        # offsets are independent. The common normalization cancels below.
        w = np.maximum(N**4 - 0.0025, 0) ** 2
        var = np.stack(
            [
                (w[:, 1] + w[:, 2]) * tx,
                (w[:, 0] * tx + w[:, 2] * ty) * 0.87**2,
                (w[:, 0] + w[:, 1]) * ty,
            ],
            axis=1,
        )
        # Compare unit residuals to the covariance of the triplanar
        # gradient projected onto the local tangent. Normalize each by its trace.
        hit = np.sum(var * (grad @ rot.T) ** 2, axis=1)
        trace = np.sum(var * (1.0 - N * N), axis=1)
        score = hit / np.maximum(trace, 1e-8)
        result.append(np.array([np.sum(score * d), np.sum(d), score.sum(), len(score)]))
    return np.array(result)


def show(label, totals):
    # A two-dimensional isotropic field scores .5.
    equal = totals[:, 2] / totals[:, 3]
    steep = totals[:, 0] / totals[:, 1]
    print(f"{label:<11} {int(totals[0, 3]):>8} equal {equal.round(5)} by slope {steep.round(5)}")


def run(samples):
    outcrop.root.mkdir(parents=True, exist_ok=True)
    var = variance()
    rotations = frames()
    out = []
    print("               counts    previous / intersection / bisector")
    for case in cases:
        terrain = load(*case)
        totals = np.zeros((len(rotations), 4))
        for j, p in enumerate((1.0, 2.0, 4.0, 8.0)):
            terms = observed_gradients(chord(terrain, p, samples), var[j + 2])
            totals += predict(terms, rotations)
        out.append(totals)
        show(case[1], totals)
    data = np.array(out)
    show("explored", data[[0, 2, 3, 5]].sum(0))
    show("check", data[[1, 4, 6]].sum(0))
    show("all", data.sum(0))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cache", type=Path, default=bands.CACHE)
    ap.add_argument("--samples", type=int, default=92000)
    args = ap.parse_args()
    outcrop.root = args.cache
    run(args.samples)
