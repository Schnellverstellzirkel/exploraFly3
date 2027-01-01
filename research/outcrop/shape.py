"""Evaluate view-space shape against a finer mesh at fixed screen points."""

import argparse
from pathlib import Path

import numpy as np


def stations(file):
    with file.open("rb") as src:
        while header := src.readline():
            w, h, focal, near, stand = map(float, header.split())
            width, height = int(w), int(h)
            d = np.fromfile(src, dtype="<f4", count=width * height).reshape(height, width)
            z = near / np.maximum(d, 1.0e-10)
            y, x = np.mgrid[1 : height - 1 : 4, 1 : width - 1 : 4]
            pts = []
            for i, j in [(0, 0), (-1, 0), (1, 0), (0, 1), (0, -1)]:
                q = z[y + j, x + i].astype(float)
                pts.append(
                    np.stack(
                        (
                            q * (x + i + 0.5 - 0.5 * w) / focal,
                            q,
                            q * (0.5 * h - y - j - 0.5) / focal,
                        ),
                        axis=-1,
                    )
                )
            p, l, r, b, t = pts
            n = np.cross(r - l, t - b)
            area = np.linalg.norm(n, axis=-1)
            smooth = (area > 1e-10) & (p[..., 1] > 0.4 * stand) & (p[..., 1] < 1.6 * stand)
            for q in (l, r, b, t):
                smooth &= np.abs(p[..., 1] - q[..., 1]) < 5 * p[..., 1] / focal
            yield header, p, n / np.maximum(area, 1e-10)[..., None], smooth, int((d == 0).sum())


def compare(reference, path):
    errs = []
    misses = 0
    for target, test in zip(stations(reference), stations(path), strict=True):
        ident, p, n, valid, _ = target
        key, q, m, ok, count = test
        if key != ident:
            raise ValueError("Different lens or scan geometry")
        misses += count
        dv = q - p
        plane = abs(np.einsum("ijk,ijk->ij", dv, n))
        angle = np.degrees(np.arccos(np.clip(np.einsum("ijk,ijk->ij", m, n), -1, 1)))
        errs.append(np.array([plane[valid], abs(dv[..., 1])[valid], angle[valid], ok[valid]]))
    dist, dz, angle, continuous = np.hstack(errs)
    solid = (continuous > 0) & (dz < 0.5)
    print(
        path.stem,
        misses,
        "empty depth samples, plane (mm) p50/95/99",
        np.round(np.percentile(dist * 1000, [50, 95, 99]), 2),
        "z (mm)",
        np.round(np.percentile(dz * 1000, [50, 95, 99]), 2),
        ">.5m %.4f%%" % (100 * np.mean(dz > 0.5)),
        "angles p50/95",
        np.round(np.percentile(angle[solid], [50, 95]), 2),
        "kept %.2f%%" % (100 * solid.mean()),
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("files", type=Path, nargs="+")
    opts = parser.parse_args()
    for path in opts.files:
        compare(opts.reference, path)
