"""Measure the instrument brow against the 1080p30 Kerrville pilot original.

Run as python3 -m research.traveler.brow pilot.mp4 before.mp4 after.mp4
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.optics.chromatic import frames
from research.traveler import cabin, compare

# Keep the old 3D rail for every comparison, including the revised mesh.
# Survey metres in the reference cabin frame, right, forward and up.
rail = np.array(
    [
        [-0.29716349, 0.68328142, -0.44480371],
        [-0.24218228, 0.72288001, -0.35583732],
        [-0.16354163, 0.74653363, -0.31931123],
        [-0.059704207, 0.7693398, -0.29484352],
        [0.059809979, 0.79550612, -0.28114375],
        [0.18539579, 0.82253063, -0.27365464],
        [0.24785842, 0.83413893, -0.264806],
        [0.33337551, 0.85238051, -0.26464388],
        [0.40741801, 0.85901386, -0.25634065],
        [0.48027703, 0.85569721, -0.24448492],
        [0.53794682, 0.85238051, -0.23596059],
        [0.6025995, 0.84740555, -0.23404534],
        [0.66676784, 0.83082229, -0.23790529],
        [0.76760995, 0.80760568, -0.24151255],
        [0.79683971, 0.72966427, -0.23766208],
        [0.76323938, 0.59865636, -0.27899286],
    ]
)
along = np.arange(0.166, 0.701, 0.002)
across = np.arange(-40, 80)


def subdivision(rail=rail, along=along):
    # Match the six chords per Catmull–Rom segment in the original loft.
    t = np.arange(6 * (len(rail) - 1) + 1) / 6
    i = np.minimum(t.astype(int), len(rail) - 2)
    s = (t - i)[:, None]
    a, b, c, d = (rail[np.clip(i + j, 0, len(rail) - 1)] for j in [-1, 0, 1, 2])
    mesh = b + 0.5 * s * (
        (c - a) + s * ((2 * a - 5 * b + 4 * c - d) + s * (3 * (b - c) - a + d))
    )
    return np.column_stack([np.interp(along, t / t[-1], q) for q in mesh.T])


def project(points=None):
    if points is None:
        points = subdivision()
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(cabin.N, 16)
    p = points[:, [0, 2, 1]] * [1, -1, 1]
    uv = np.stack([cabin.projected(p, r[6:12]) for r in poses])
    uv += cabin.rolling_offset(uv) - 0.5
    normal = np.gradient(uv, axis=1)[:, :, ::-1] * [-1, 1]
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    return uv, normal


def sample(path, start, uv, normal, across=across):
    strips = np.empty((cabin.N, uv.shape[1], len(across)), np.uint8)
    masks = [compare.support(135), compare.support(0)]
    for i, (y, _, _) in enumerate(frames(path, start, cabin.N)):
        xy = (uv[i, :, None] + normal[i, :, None, :] * across[:, None]).astype("f")
        row = cv.remap(y, xy, None, cv.INTER_LINEAR)
        valid = cv.remap(masks[i < 135], xy, None, cv.INTER_LINEAR)
        row[valid < 255] = 0
        strips[i] = row
    return strips


def edges(strips):
    # Keep only measurable intervals with high contrast on both sides.
    # Split the difference between the peak and a 46-code dark return.
    # Select the connected run containing that peak.
    a = strips.astype(np.float32)
    peak = 32 + np.argmax(a[..., 32:62], axis=2)

    def value(i):
        j = np.clip(i, 0, a.shape[2] - 1)
        return np.take_along_axis(a, j[..., None], axis=2)[..., 0]

    high = value(peak)
    target = 0.5 * (high + 46)
    j = np.arange(a.shape[2])
    low = a < target[..., None]
    left = 1 + np.max(np.where((j < peak[..., None]) & low, j, -1), axis=2)
    right = np.min(np.where((j > peak[..., None]) & low, j, a.shape[2]), axis=2)
    valid = (high > 150) & (left > 16) & (right < 73) & (right - left >= 3)
    valid &= (
        (value(left - 2) > 18)
        & (value(left - 1) > 18)
        & (value(right) > 18)
        & (value(right + 2) > 18)
    )

    def crossing(i):
        b = value(i - 1)
        den = np.where(valid, value(i) - b, 1.0)
        return i - 1 + across[0] + (target - b) / den

    return np.where(
        valid[..., None], np.stack([crossing(left), crossing(right)], axis=2), np.nan
    )


def measure(source, movie, pilot):
    projected = edges(movie)
    error = movie.astype(np.float32) - source
    delta = np.diff(error, axis=0)
    t = np.arange(cabin.N)
    for name, use in [
        ("all", np.ones(cabin.N, bool)),
        ("held", (t // 30) % 3 == 1),
        ("other", (t < 390) | (t >= 570)),
    ]:
        print(name)
        pairs = use[:, None] & np.isfinite(projected[:, :, 0] + pilot[:, :, 0])
        distance = projected[pairs] - pilot[pairs]
        print(
            "detected",
            len(distance),
            "of",
            np.count_nonzero(use[:, None] & np.isfinite(pilot[:, :, 0])),
            "median absolute edge errors",
            np.median(abs(distance), axis=0).round(2),
        )
        front = pilot[:, :, 0, None]
        back = pilot[:, :, 1, None]
        for label, region in [
            ("lip", (across >= -15) & (across < 25)),
            ("shelf", (across >= front + 2) & (across < back - 2)),
            ("face", (across >= 25) & (across < 76)),
            (
                "plate",
                (along[None, :, None] > 0.485)
                & (along[None, :, None] < 0.64)
                & (across > 25),
            ),
        ]:
            q = use[:, None, None] & region & (source > 0)
            both = q[:-1] & q[1:]
            diff = abs(error[q])
            print(
                f"{label:6} n {q.sum():7d} Y {movie[q].mean():6.2f} MAE {diff.mean():5.2f} RMS {(diff @ diff / len(diff)) ** 0.5:5.2f} change {abs(delta[both]).mean():4.2f}"
            )


def run(reference, movies):
    uv, normal = project()
    source = sample(reference, 118, uv, normal)
    pilot = edges(source)
    train = (np.arange(cabin.N) // 30) % 3 != 1
    for where in np.arange(0.22, 0.68, 0.02):
        rows = pilot[train][:, abs(along - where) < 0.004].reshape(-1, 2)
        if np.any(np.isfinite(rows)):
            print(
                f"station {where:.2f} median crossings",
                np.nanmedian(rows, axis=0).round(2),
            )
    for movie in movies:
        print(movie)
        measure(source, sample(movie, 0, uv, normal), pilot)


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("movies", type=Path, nargs="*")
    args = parser.parse_args()
    run(args.reference, args.movies)
