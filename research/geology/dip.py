"""Estimate the orientation of short-scale terrain detail from NDH windows.

This is a numerical surface statistic on elevations. It cannot determine
lithological foliation or measure true fault angles.
"""

from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter
import tifffile


def normal(v):
    length = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(length, .00001)


def dot(a, b):
    return (a*b).sum(axis=-1, keepdims=True)


def directions():
    azimuth, dip = np.indices((36, 10), dtype="f")
    azimuth = azimuth.ravel()*np.pi/18
    dip = dip.ravel()*np.pi/18
    d = np.stack((np.sin(azimuth)*np.sin(dip),
                  np.cos(azimuth)*np.sin(dip), np.cos(dip)), axis=-1)
    return np.rad2deg(azimuth), np.rad2deg(dip), d


def measure(path, rng):
    h = tifffile.imread(path)[::-1]
    macro = gaussian_filter(h, 6)
    sy, sx = np.gradient(macro)
    slope = np.hypot(sx, sy)
    n = normal(np.stack([-sx, -sy, np.ones_like(sx)], axis=-1))
    azimuth, dip, d = directions()
    print(path.name)
    for radius in (.7, 1.9, 3.8):
        gy, gx = np.gradient(gaussian_filter(h, radius)-macro)
        grad = np.stack([gx, gy, np.zeros_like(gx)], axis=-1)
        grad -= dot(grad, n)*n
        magnitude = np.linalg.norm(grad, axis=2)
        grad = normal(grad)
        for height, lo, hi in [(800., .25, 2.8), (1100., .45, 1.6)]:
            use = ((h > height) & (slope > lo) & (slope < hi) &
                   (magnitude > .04) & (magnitude < 2.))
            points = np.flatnonzero(use)
            if len(points) < 100:
                continue
            idx = points[rng.integers(len(points), size=3500)]
            normals = n.reshape(-1, 3)[idx]
            gradients = grad.reshape(-1, 3)[idx]
            # Squared alignment with each projected axis in the tangent
            # plane. Fade directions whose projections are degenerate.
            score = ((gradients @ d.T)**2 /
                     np.maximum(.05, 1.-(normals @ d.T)**2)).mean(axis=0)
            i = np.argmax(score)
            print(f"{radius:g} m, z>{height:g}, n={len(points)}  "
                  f"azimuth {azimuth[i]:.0f} dip {dip[i]:.0f}  "
                  f"mean squared cosine {score[i]:.3f}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[2] / ".cache/geology"
    rng = np.random.default_rng(42)
    for source in ("vatnDTM.tif", "oldenDTM.tif"):
        measure(root / source, rng)
