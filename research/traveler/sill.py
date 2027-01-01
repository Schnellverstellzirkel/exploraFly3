"""Measure windshield-foot parallax and test a radial depth hypothesis.

Run as python3 -m research.traveler.sill pilot.mp4 before.mp4 after.mp4
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import brow, cabin, foot


def residual(delta, held, terms, priors):
    # A robust linear solve at each station. Priors regularize stations
    # with little camera motion or only a handful of visible samples.
    features = np.stack(np.broadcast_arrays(np.ones_like(delta), *terms), axis=-1)
    target = np.where(np.isfinite(delta), delta, 0)
    weights = np.isfinite(delta) & ~held[:, None]
    ridge = np.diag(1 / np.square([0.8, *priors]))
    error = target
    for _ in range(6):
        w = weights / np.sqrt(1 + (error / 1.1) ** 2)
        normal = np.einsum("tsi,tsj,ts->sij", features, features, w)
        rhs = np.einsum("tsi,ts->si", features, w * target)
        beta = np.linalg.solve(normal + ridge, rhs[..., None])[..., 0]
        error = target - np.einsum("tsi,si->ts", features, beta)
    return error


def profile(source, aim, movie, edge, valid):
    # Align each pair at the measured 135-code drop. Use the same
    # bearings in both movies and reject missing or masked samples.
    t, u = np.where(valid)
    offsets = np.array([-3, -2, -1, 1, 2, 3, 5, 7, 9])

    def cross(frames, z):
        x = z[t, u, None] + offsets - foot.across[0]
        j = np.floor(x).astype(int)
        a = frames[t[:, None], u[:, None], j]
        b = frames[t[:, None], u[:, None], j + 1]
        return (a > 0) & (b > 0), a * (j + 1 - x) + b * (x - j)

    clear, a = cross(source, aim)
    visible, b = cross(movie, edge)
    keep = (clear & visible).all(axis=1)
    print("Profile offsets (px)", offsets, "pairs", keep.sum())
    if np.any(keep):
        for name, y in [("pilot", a), ("model", b)]:
            print(name, "Y'", np.median(y[keep], axis=0).round(1))


def run(reference, movies, profiles=False):
    u = np.arange(0.08, 0.72, 0.001)
    points = brow.subdivision(foot.seam, u)
    uv, normal = brow.project(points)
    # Derivative in pixels per fractional change in distance along each
    # survey ray. Use the same readout correction in both projections.
    offset = brow.project(1.01 * points)[0] - uv
    depth = 100 * np.sum(offset * normal, axis=-1)
    track = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(cabin.N, 16)
    phase = 2 * track[:, 12:13].astype(float)
    held = (np.arange(cabin.N) // 30) % 3 == 1
    center = (u > 0.12) & (u < 0.68)
    bead = (foot.across >= -4) & (foot.across < 4)
    source = brow.sample(reference, 118, uv, normal, foot.across)
    aim, width = foot.crossings(source)

    for path in movies:
        movie = brow.sample(path, 0, uv, normal, foot.across)
        edge, gap = foot.crossings(movie)
        delta = edge - aim
        print(path)
        for label, rows in [("all", np.ones_like(held)), ("held", held)]:
            region = rows[:, None] & center
            print(label, "n", np.isfinite(delta[region]).sum())
            for name, error in [("edge", delta), ("width", gap - width)]:
                q = np.nanpercentile(abs(error[region]), [50, 90])
                print(f"{name} median / p90 {q[0]:.3f} / {q[1]:.3f} px")
            valid = region[..., None] & bead & (source > 0)
            y = movie[valid].astype(float) - source[valid]
            print(f"bead Y' MAE {abs(y).mean():.3f} RMS {np.sqrt(np.mean(y * y)):.3f}")

        if profiles:
            broad = held[:, None] & center & (width > 7) & (gap > 7)
            profile(source, aim, movie, edge, broad)
        check = held[:, None] & center & np.isfinite(delta)
        print(f"held measured mean {abs(delta[check]).mean():.3f} px")
        for label, terms, priors in [
            ("offset", [], []),
            ("offset + depth", [depth], [0.02]),
            ("offset + 2P", [np.sin(phase), np.cos(phase)], [0.5, 0.5]),
        ]:
            error = residual(delta, held, terms, priors)
            print(f"held model residual {label} {abs(error[check]).mean():.3f} px")


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("movies", type=Path, nargs="+")
    parser.add_argument("--profile", action="store_true", help="print held seal profiles")
    args = parser.parse_args()
    run(args.reference, args.movies, args.profile)
