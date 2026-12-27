"""Track luminance at metric points on a barn roof through the habitat lab film."""
import argparse
from pathlib import Path
import cv2
import numpy as np


def samples(file):
    rows = np.loadtxt(file)
    roof = rows[np.argmin(np.linalg.norm(rows[:, :2] - (4906., -2212.), axis=1))]
    x, y, z, kind, u, v, length, width, eave, rise = roof
    if kind != 1 or abs(y + 2212.) > 1:
        raise ValueError("Check test settlement location")
    a, b = np.meshgrid(np.linspace(-length / 2 + .46, length / 2 - .46, 80),
                       np.linspace(.46, width / 2 - .46, 28))
    a = np.tile(a.ravel(), 2)
    b = np.concatenate((b.ravel(), -b.ravel()))
    s = np.sign(b) * 2 * rise / width
    point = np.column_stack((x + u * a - v * b, y + v * a + u * b, z + eave + rise - b * s))
    normal = np.column_stack((-v * s, u * s, np.ones_like(s))) / np.sqrt(1 + s[:, None] ** 2)
    return point, normal


def project(point, normal, frame):
    t = 32 * (3.5 - frame / 60)
    eye = np.array([4887 + t, -2174 + .16 * t, 25 + .0017 * t * t])
    forward = (4887 + .56 * t, -2211 + .13 * t, 8.) - eye
    forward /= np.linalg.norm(forward)
    r = np.cross(forward, (0, 0, 1))
    r /= np.linalg.norm(r)
    angle = np.deg2rad(.03 * t)
    right = r * np.cos(angle) - np.cross(r, forward) * np.sin(angle)
    ray = point - eye
    scale = (480 / np.tan(np.deg2rad(23))) / (ray @ forward)
    x = 719.5 + scale * (ray @ right)
    y = 479.5 - scale * (ray @ np.cross(right, forward))
    front = -np.sum(ray * normal, axis=1) > .28 * np.linalg.norm(ray, axis=1)
    return x, y, front & (x > 2) & (x < 1437) & (y > 2) & (y < 957) & (scale > 0)


def track(path, points):
    cap = cv2.VideoCapture(str(path))
    samples = []
    for i in range(420):
        ok, rgb = cap.read()
        if not ok or rgb.shape[:2] != (960, 1440):
            raise ValueError(f"{path} missing 1440x960 frame {i}")
        x, y, mask = project(*points, i)
        # Bilinear readings at the same locations on the two roof slopes.
        x0 = np.clip(np.floor(x).astype(int), 0, 1438)
        y0 = np.clip(np.floor(y).astype(int), 0, 958)
        channel = np.array([.0722, .7152, .2126])

        def row(n):
            return ((1 - (x - x0)) * (rgb[n, x0] @ channel)
                    + (x - x0) * (rgb[n, x0 + 1] @ channel))

        luma = (1 - (y - y0)) * row(y0) + (y - y0) * row(y0 + 1)
        samples.append(np.where(mask, luma, np.nan))
    cap.release()
    samples = np.asarray(samples)
    residual = np.abs(np.diff(samples, n=2, axis=0))
    residual = residual[np.isfinite(residual)]
    print(path, len(residual), "triples, luma median %.1f" % np.nanmedian(samples),
          "abs 2nd difference p50/95/99", np.round(np.percentile(residual, [50, 95, 99]), 2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roofs", type=Path)
    parser.add_argument("films", nargs="+", type=Path)
    args = parser.parse_args()
    points = samples(args.roofs)
    for path in args.films:
        track(path, points)
