"""Compare 3D surfaces by metre-scale relief about the local best-fitting plane.

Read raw single-sweep windows from Mohadjer (2020), doi:10.5069/G9GQ6VX7,
or an engine export. Windows have independent coordinate frames.
"""

import argparse
import hashlib
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree

# Trim near vertical sweep reversals in the first public LAZ tile.
# Start and end are *record numbers*, not a global coordinate box.
WINDOWS = (
    (50000, 2300000),
    (3850000, 5950000),
    (7100000, 10600000),
    (12700000, 16100000),
    (20250000, 23600000),
    (24500000, 26800000),
    (28800000, 30650000),
    (34300000, 36500000),
    (36750000, 38800000),
    (40750000, 43100000),
)
SHA256 = "46b983aba4513346463d9d8bae5a99eeea8105affc2b684f22de05e763bb67cf"
SCALES = (0.5, 1.0, 2.0, 4.0, 8.0, 16.0)


def thin(p, step):
    # Keep one original sample per voxel. A centroid would fill small
    # gaps and make angular edges smoother than the observations.
    x, y, z = np.floor(p.T / step).astype(np.int64)
    code = x + ((y + (z << 20)) << 20)
    _, i = np.unique(code, return_index=True)
    return p[i]


def fit(cloud, core, radius):
    # Orthogonal regression. Solve about the local sample mean (including
    # the reference point would bias a fit at a protruding tip).
    a = cKDTree(cloud)
    groups = a.query_ball_point(core, radius, return_sorted=False)
    n = np.fromiter(map(len, groups), dtype=np.int64)
    labels = np.repeat(np.arange(len(core)), n)
    points = (cloud[np.concatenate(groups).astype(np.int64)] - core[labels]) / radius

    def avg(v):
        return np.bincount(labels, weights=v, minlength=len(core)) / np.maximum(n, 1)

    centre = np.column_stack([avg(axis) for axis in points.T])
    residual = points - centre[labels]
    moments = np.empty((len(core), 3, 3))
    for i in range(3):
        for j in range(i + 1):
            moments[:, i, j] = moments[:, j, i] = avg(residual[:, i] * residual[:, j])
    eig, basis = np.linalg.eigh(moments)
    # Reject isolated returns, one-dimensional strips and boundary points
    # with a strongly one-sided footprint.
    reliable = (n >= 12) & (eig[:, 1] > 0.064) & (np.linalg.norm(centre, axis=1) < 0.34)
    return np.sqrt(np.maximum(0, eig[:, 0])) * radius, basis[:, :, 0], reliable


def sample(cloud, count, seed):
    # A rotated lattice gives the same sampling procedure to scans and
    # game meshes with unrelated principal directions.
    rng = np.random.default_rng(seed)
    q = np.linalg.qr(rng.normal(size=(3, 3)))[0]
    p = (cloud.astype(np.float64) - cloud[0]) @ q
    core = thin(p, 0.5)
    core = core[rng.choice(len(core), min(count, len(core)), replace=False)]
    cloud = thin(p, 0.11)
    arrays = []
    for i, r in enumerate(SCALES):
        if r >= 2.0:
            cloud = thin(cloud, r / 12.0)
        rms, n, ok = fit(cloud, core, r)
        if i == 0:
            anchor, valid = n, ok
        angle = np.rad2deg(np.arccos(np.clip(abs((anchor * n).sum(1)), 0.0, 1.0)))
        arrays.append(np.column_stack((rms, angle, valid & ok)))
    return np.stack(arrays)


def scan(path):
    import laspy

    with path.open("rb") as fp:
        if hashlib.file_digest(fp, "sha256").hexdigest() != SHA256:
            raise ValueError("This experiment needs the unmodified lauterbrunnen_tile.laz")
    with laspy.open(path, laz_backend=laspy.LazBackend.Lazrs) as src:
        for i, (start, stop) in enumerate(WINDOWS):
            src.seek(start)
            s = src.read_points(stop - start)
            yield i, np.stack((s.x, s.y, s.z), axis=1)


def game(path):
    with path.open("rb") as fp:
        i = 0
        while line := fp.readline():
            w, h, focal, near, range0 = map(float, line.split())
            w, h = int(w), int(h)
            depth = np.fromfile(fp, "<f4", count=w * h).reshape(h, w)
            # Ignore a gap that reveals the far side of the valley.
            y, x = np.nonzero((depth > near / (1.6 * range0)) & (depth < near / (0.4 * range0)))
            z = near / depth[y, x].astype(float)
            yield (
                i,
                np.stack(
                    ((x + 0.5 - 0.5 * w) * z / focal, (0.5 * h - y - 0.5) * z / focal, z), axis=1
                ),
            )
            i += 1


def report(tag, data):
    print(tag)
    print("radius   valid   roughness mm p10/50/90     angle to 0.5 m p50/90")
    for r, rows in zip(SCALES, data):
        rms, angle = rows[rows[:, 2] > 0, :2].T
        if not len(rms):
            print(f"{r:5.1f}       0")
            continue
        print(
            f"{r:5.1f}m {len(rms):7d}   "
            + " ".join(f"{x:7.2f}" for x in np.percentile(rms * 1000, [10, 50, 90]))
            + "       "
            + " ".join(f"{x:5.1f}" for x in np.percentile(angle, [50, 90]))
        )


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("file", type=Path)
    args.add_argument("--count", type=int, default=1280)
    args.add_argument("--save", type=Path)
    args.add_argument("--verbose", action="store_true")
    conf = args.parse_args()
    sets = scan(conf.file) if conf.file.suffix == ".laz" else game(conf.file)
    results = {}
    for i, p in sets:
        if p.ndim != 2 or p.shape[1] != 3 or len(p) < 16 or not np.isfinite(p).all():
            raise ValueError("Expected sets of 3D surface points")
        data = sample(p, conf.count, 100 + i)
        results[f"s{i}"] = data
        if conf.verbose:
            report(i, data)
    report(conf.file, np.concatenate(list(results.values()), axis=1))
    if conf.save:
        np.savez(conf.save, **results)


if __name__ == "__main__":
    main()
