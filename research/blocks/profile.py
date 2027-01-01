"""Measure clast shape and projected dominance from a build/blocks mesh dump."""

import sys
from pathlib import Path

import numpy as np


def unit(x):
    return x / np.maximum(1e-12, np.linalg.norm(x, axis=-1, keepdims=True))


def dimensions(points, normals):
    # Approximate oriented box. Search all supporting planes and all
    # projected point pairs, including the edges of each 2D convex hull.
    directions = unit((points[:, None] - points[None, :]).reshape(-1, 3))
    side = np.cross(directions[:, None, :], normals[None, :, :])
    ok = np.linalg.norm(side, axis=2) > 1e-5
    normal = np.broadcast_to(normals, side.shape)[ok]
    side = unit(side[ok])
    axes = np.stack((np.cross(side, normal), side, normal), axis=1)
    sizes = np.ptp(axes @ points.T, axis=2)
    return np.sort(sizes[np.argmin(np.prod(sizes, axis=1))])


def exposed(triangle):
    # Cut at the local tangent. The real terrain curves under the block.
    polygon = []
    for a, b in zip(triangle, np.roll(triangle, 1, axis=0)):
        if (a[2] >= 0) != (b[2] >= 0):
            polygon.append(a + (b - a) * (a[2] / (a[2] - b[2])))
        if a[2] >= 0:
            polygon.append(a)
    return np.asarray(polygon)


def support():
    # Root and packed support for the nearest block in the measured s6
    # stream at 85bbbb4. Keep these fixed when swapping mesh libraries.
    root = np.array([4392.083008, -15083.184570, 956.162698])
    n, t = unit(np.array([-24., -82., 94.])), np.array([121., 8., 37.])
    t = unit(t - (t @ n) * n)
    return root, np.stack((t, np.cross(n, t), n)), 3.71113515


def camera(azimuth, elevation):
    az, el = np.radians([azimuth, elevation])
    right = np.array([np.cos(az), -np.sin(az), 0.])
    fwd = np.array([np.sin(az) * np.cos(el), np.cos(az) * np.cos(el), np.sin(el)])
    return np.stack((right, np.cross(fwd, right), fwd))


def heath(triangles, ids):
    root, axes, diameter = support()
    eye = np.array([4385.14666, -15084.95376, 954.27580])
    view = camera(76.3, 17.7)
    area = np.zeros(14)
    for tri, index in zip(triangles, ids):
        face = exposed(tri)
        if len(face) < 3:
            continue
        p = (diameter * face @ axes + (root - eye)) @ view.T
        x, y = (p[:, :2] / p[:, 2, None]).T
        area[index] += max(0, y @ np.roll(x, -1) - x @ np.roll(y, -1))
    return area.max() / area.sum()


def library(path):
    raw = Path(path).read_bytes()
    count = len(raw) // (40 * 16)
    vertices = np.frombuffer(raw, '<i2', count * 24 * 8).reshape(count, 24, 8)
    planes = np.frombuffer(raw, '<f4', count * 14 * 4, count * 24 * 16).reshape(count, 14, 4)
    indices = np.frombuffer(raw, '<u2', 132, count * 40 * 16).reshape(44, 3)
    return vertices[:, :, :3] / 32767., planes.astype(float), indices


def report(path):
    vertices, planes, indices = library(path)
    az = np.radians(np.arange(0, 360, 10))
    views = np.stack([np.sin(az), np.cos(az), np.full_like(az, .28)])
    metrics = []
    for i, points in enumerate(vertices[:48]):
        n = planes[i, :, :3]
        c, _, a = dimensions(points, n)
        triangles = points[indices]
        p, q, r = triangles.transpose(1, 0, 2)
        normals = np.cross(q - p, r - p)
        ids = np.argmax(unit(normals) @ n.T, axis=1)
        areas = np.zeros((14, views.shape[1]))
        np.add.at(areas, ids, np.maximum(0, normals @ views))
        share = areas.max(axis=0) / areas.sum(axis=0)
        metrics.append([a / c, share.mean(), np.quantile(share, .95)])
        if i == 39:
            print("s6 visible face share", round(heath(triangles, ids), 4))
    print("A/C, mean largest face share, p95 largest face share")
    print("mean", np.mean(metrics, axis=0).round(4))
    print("median", np.median(metrics, axis=0).round(4))


if __name__ == "__main__":
    for name in sys.argv[1:]:
        print(name)
        report(name)
