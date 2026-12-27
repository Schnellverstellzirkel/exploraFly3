"""Measure a bonded glass border in the native frame or decoded film.

The pilot positions move the probes. Neither viewport is resampled or
registered. Keep the same probes for all builds of the renderer.
"""

import argparse
from pathlib import Path

import cabin
import compare
import contours
import numpy as np
from header import arc
from scipy.spatial.transform import Rotation


def probes(rig):
    profiles = np.load(rig / "profiles.npz")
    a, b = (arc(profiles[k], 10) for k in ("seal", "flange"))
    u = np.arange(len(a)) * 0.1
    v = np.array([0.16, 0.33, 0.52, 0.70, 0.87])[:, None]
    p = a[None, :, :] * (1.0 - v[:, :, None]) + b[None, :, :] * v[:, :, None]
    p[:, :, 2] -= 4.0 * v * (1.0 - v) * 0.004
    tracks = np.fromfile(rig / "kerrville.track", dtype="<f4").astype(float).reshape(-1, 16)
    r = Rotation.from_rotvec(tracks[:, 6:9]).as_matrix()
    x = (r @ p.reshape(-1, 3).T).transpose(0, 2, 1) + tracks[:, None, 9:12]
    uv = cabin.K[:2, 2] + cabin.K[0, 0] * x[:, :, :2] / x[:, :, 2:]
    uv += cabin.rolling_offset(uv)
    mask = contours.unmasked(np.arange(len(tracks))[:, None], uv)
    # Keep an interior profile for the response check. Include both
    # directions and both ends of the arch in the all-samples score.
    interior = ((u > 3.9) & (u < 15.5) & (v > 0.28) & (v < 0.91)).ravel()
    return np.floor(uv).astype(int), mask, interior


def measure(frames, real, synth, coordinates, title):
    xy, mask, interior = coordinates
    counts = np.zeros(2, dtype=np.int64)
    totals = np.zeros(2, dtype=np.float64)
    for k, ref, pic in zip(frames, real, synth, strict=True):
        x, y = xy[k, mask[k]].T
        delta = np.mean(np.abs(ref[y, x].astype(float) - pic[y, x]), axis=1)
        core = delta[interior[mask[k]]]
        counts += [len(core), len(delta)]
        totals += [core.sum(), delta.sum()]
    avg = totals / counts
    print(
        f"{title} · RGB MAE {avg[0]:.3f} over {counts[0]:,} interior samples, "
        f"{avg[1]:.3f} over {counts[1]:,} on the entire rim"
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("rig", type=Path)
    p.add_argument("source", type=Path)
    p.add_argument("render", type=Path)
    args = p.parse_args()
    positions = probes(args.rig)
    if args.render.is_dir():
        for label, sample in [("Fit", compare.FIT), ("Check", compare.CHECK)]:
            measure(
                [(t - 118) * 30 for t in sample],
                compare.stills(args.source, sample),
                compare.stills(args.render, sample),
                positions,
                label,
            )
    else:
        measure(
            range(compare.FRAMES),
            compare.film(args.source, 118),
            compare.film(args.render, 0),
            positions,
            "Film",
        )
