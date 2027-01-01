"""Measure the joint at the foot of the Traveler windshield.

Run as python3 -m research.traveler.foot pilot.mp4 before.mp4 after.mp4
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import brow, cabin

# Freeze the survey curve for the whole comparison, including the
# 16 original stations in engine/traveler_sections.inc.
seam = np.array(
    [
        [-0.3099226, 0.8076057, -0.4294655],
        [-0.2491291, 0.8822304, -0.3772755],
        [-0.1388066, 0.9618302, -0.3238455],
        [-0.0521059, 1.0414299, -0.3131540],
        [0.0129984, 1.0629882, -0.3023639],
        [0.0900751, 1.0878631, -0.2906841],
        [0.1428719, 1.1011297, -0.2853963],
        [0.2389884, 1.1226880, -0.2768688],
        [0.3172365, 1.1276630, -0.2728127],
        [0.3804831, 1.1243463, -0.2708577],
        [0.4590996, 1.1193713, -0.2711739],
        [0.5240560, 1.1077630, -0.2730037],
        [0.6178359, 1.0845465, -0.2806015],
        [0.7154636, 1.0430883, -0.2910292],
        [0.8127946, 0.9767551, -0.3030697],
        [0.8609888, 0.8175557, -0.3700826],
    ]
)
along = np.arange(0.015, 0.911, 0.001)
across = np.arange(-24, 40)


def crossings(samples):
    # Keep the temporary slope and threshold arrays small at 1080p.
    pieces = [block(samples[i : i + 48]) for i in range(0, len(samples), 48)]
    return tuple(np.concatenate(group) for group in zip(*pieces))


def block(samples):
    # Find the steepest drop across a two-pixel footprint near the
    # projected bead and the last 135-code crossing beside the drop.
    y = samples.astype(np.float32)
    k = np.arange(len(across))
    dz = y[..., :-2] - y[..., 2:]
    dz *= (across[1:-1] >= -10) & (across[1:-1] <= 12)
    drop = np.argmax(dz, axis=-1) + 1

    def value(i):
        j = np.clip(i, 0, len(across) - 1)
        return np.take_along_axis(y, j[..., None], axis=-1)[..., 0]

    j = np.max(np.where((k <= drop[..., None] + 1) & (y >= 135), k, -99), axis=-1)
    valid = (
        (value(j - 3) > 125)
        & (value(j + 2) > 15)
        & (value(j + 2) < 120)
        & (j >= 11)
        & (j < 42)
        & (value(j) - value(j + 1) > 5)
    )
    slope = np.where(valid, value(j + 1) - value(j), 1)
    edge = across[0] + j + (135 - value(j)) / slope

    # Estimate the exposed width from the return to 91 codes on the mat.
    # Skip cut profiles, continuity failures and publisher masks.
    r = np.min(np.where((k > j[..., None] + 1) & (y >= 91), k, 99), axis=-1)
    both = (
        valid
        & (r < 56)
        & (value(r - 1) > 15)
        & (value(r - 1) < 91)
        & (value(r + 1) > 75)
    )
    slope = np.where(both, value(r) - value(r - 1), 1)
    width = across[0] + r + (91 - value(r)) / slope - edge
    return np.where(valid, edge, np.nan), np.where(both, width, np.nan)


def measure(source, movie, targets):
    t = np.arange(cabin.N)
    aim, gap = targets
    edge, width = crossings(movie)
    error = np.subtract(movie, source, dtype=np.int16)
    delta = np.diff(error, axis=0)
    for name, keep in [
        ("all", t >= 0),
        ("held", (t // 30) % 3 == 1),
        ("outside", (t < 360) | (t >= 480)),
    ]:
        print(name)
        region = keep[:, None] & (along >= 0.08) & (along < 0.72)
        pair = region & np.isfinite(aim + edge)
        complete = region & np.isfinite(gap + width)
        print(
            "edges",
            pair.sum(),
            "of",
            np.count_nonzero(region & np.isfinite(aim)),
            "px",
            np.median(abs(edge[pair] - aim[pair])).round(2),
            "widths",
            complete.sum(),
            "of",
            np.count_nonzero(region & np.isfinite(gap)),
            "px",
            np.median(abs(width[complete] - gap[complete])).round(2),
        )
        for label, lo, hi, first, last in [
            ("full", 0.08, 0.72, -16, 26),
            ("bead", 0.08, 0.72, -4, 4),
            ("seal", 0.08, 0.72, 4, 13),
            ("mat", 0.08, 0.72, 13, 35),
            ("fitting", 0.19, 0.281, 5, 25),
        ]:
            q = (
                keep[:, None, None]
                & ((along >= lo) & (along < hi))[:, None]
                & ((across >= first) & (across < last))
                & (source > 0)
            )
            both = q[1:] & q[:-1]
            d = error[q].astype(np.float32)
            print(
                f"{label:8} n {d.size:9d} MAE {abs(d).mean():5.2f} RMS {np.sqrt(np.mean(d * d)):5.2f} change {np.mean(abs(delta[both])):5.2f}"
            )


def run(reference, movies, observations):
    points = brow.subdivision(seam, along)
    uv, normal = brow.project(points)
    source = brow.sample(reference, 118, uv, normal, across)
    targets = crossings(source)
    if observations:
        # Keep camera coordinates centred on (960,540). For OpenCV
        # subtract half a pixel before resampling the image.
        ok = (along >= 0.12) & (along < 0.686)
        np.savez(
            observations,
            stations=along[ok],
            point=points[ok],
            projection=uv[:, ok] + 0.5,
            normal=normal[:, ok],
            edge=targets[0][:, ok],
        )
    for movie in movies:
        print(movie)
        measure(source, brow.sample(movie, 0, uv, normal, across), targets)


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("movies", type=Path, nargs="*")
    parser.add_argument(
        "--observations", type=Path, help="Write the pilot edge survey to an NPZ file"
    )
    args = parser.parse_args()
    run(args.reference, args.movies, args.observations)
