"""Learn bounded 10 m terrain stencils with separate edge and interior alphabets."""

import argparse
from pathlib import Path

import bands
import numpy as np
from scipy.spatial import cKDTree


def fold(key):
    # Hold out complete 5.12 km cells, including the southern Geiranger coast.
    return ((key >> 21) * 8 + ((key >> 9) & 7)) % 5 == 2


def metric(side):
    # Weight derivatives as well as positions. Edges shared by two cells
    # are encoded once. Only differences within the vector are known here.
    n = 3 * side
    point = np.eye(n).reshape((side, 3, n))
    dx = np.diff(point, axis=1).reshape((-1, n))
    dy = np.diff(point, axis=0).reshape((-1, n))
    return np.linalg.cholesky(np.eye(n) + 0.65 * (dx.T @ dx + dy.T @ dy))


def dictionary(rng, points, side, count):
    # Power-of-two strata keep rare projecting features represented. A raw
    # squared distance fit spends too many centres on near-vertical walls.
    w = metric(side)
    points = points.astype(np.float64)
    size = np.sqrt(np.mean(points**2, axis=1))
    importance = (0.02 + size / 128) ** (-1.25)
    weights = importance / (1 + importance / 32)
    bins = np.clip(np.floor(np.log2(np.maximum(1.0, size))) - 2, 0, 8).astype(int)
    hist = np.bincount(bins, minlength=9)
    # Give all scales support. Reserve code 0 for no survey and 1 for an
    # exact match to the host plane.
    seeds = hist**0.5 * (1 + np.arange(9) * 0.35)
    parts = 1 + np.floor((count - 11) * seeds / seeds.sum()).astype(int)
    parts[4] += count - 2 - parts.sum()
    centres = np.concatenate(
        [
            points[rng.choice(np.flatnonzero(bins == i), n, replace=False)]
            for i, n in enumerate(parts)
        ]
    )
    features = points @ w
    for step in range(16):
        tree = cKDTree(np.vstack([np.zeros((1, points.shape[1])), centres]) @ w)
        d, idx = tree.query(features, workers=1)
        if step % 5 == 0:
            print(
                side,
                step,
                len(centres),
                round(np.sqrt(np.average(d * d, weights=weights)), 4),
                flush=True,
            )
        mass = np.bincount(idx, weights=weights, minlength=count - 1)[1:]
        valid = mass > 0
        for k, axis in enumerate(points.T):
            total = np.bincount(idx, weights=axis * weights, minlength=count - 1)[1:]
            centres[valid, k] = total[valid] / mass[valid]
        if not valid.all():
            centres[~valid] = points[
                np.argpartition(weights * d * d, valid.sum() - len(valid))[
                    valid.sum() - len(valid) :
                ]
            ]
    return np.rint(np.vstack([np.zeros((2, points.shape[1])), centres])).astype("<i2")


def training(path):
    rng = np.random.default_rng(4708)
    rows = []
    for region in ("fjord", "olden"):
        data = np.memmap(path / (region + ".samples"), bands.DTYPE, "r")
        subset = data[rng.choice(len(data), 262144, replace=False)]
        rows.append(subset["target"][~fold(subset["key"])])
    samples = np.vstack(rows)
    edge = dictionary(rng, samples[:, :6].reshape(-1, 3)[::3], 1, 64)
    interior = dictionary(rng, samples[:, 6:], 3, 4096)
    np.savez(path / "book.npz", edge=edge, interior=interior)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--path", type=Path, default=bands.CACHE)
    args = parser.parse_args()
    training(args.path)
