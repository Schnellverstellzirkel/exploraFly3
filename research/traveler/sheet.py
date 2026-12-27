"""Interpolate rigid anchors on a curved surface bounded by surveyed edges.

The 2D chart consists of bearings from the reference eye. Interpolate
inverse depth, so planes have zero curvature in this chart. No runtime fit.
"""

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve
from scipy.spatial import Delaunay


def dot(x, y):
    return np.sum(x * y, axis=-1)


def cross(u, v):
    return u[..., 0] * v[..., 1] - u[..., 1] * v[..., 0]


def inside(ring, x):
    # Odd-even crossings in the polygon's parameter plane.
    inside = np.zeros(len(x), dtype=bool)
    for a, b in zip(ring, np.roll(ring, 1, axis=0), strict=True):
        if a[1] != b[1]:
            hit = (x[:, 1] > a[1]) != (x[:, 1] > b[1])
            inside ^= hit & (x[:, 0] < a[0] + (x[:, 1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]))
    return inside


def points(ring, fixed, step):
    lo, hi = np.min(ring, axis=0), np.max(ring, axis=0)
    y, x = np.mgrid[lo[1] : hi[1] : step * 0.8660254, lo[0] : hi[0] : step]
    x[1::2] += step * 0.5
    pts = np.column_stack((x.ravel(), y.ravel()))
    pts = pts[inside(ring, pts)]
    for p, r in zip(ring, np.roll(ring, -1, axis=0), strict=True):
        centre = 0.5 * (p + r)
        keep = np.sum((pts - centre) ** 2, axis=1) > max(
            0.26 * np.sum((p - r) ** 2), (0.56 * step) ** 2
        )
        pts = pts[keep]
    for f in fixed:
        pts = pts[np.sum((pts - f) ** 2, axis=1) > (0.64 * step) ** 2]
    return np.vstack((ring, fixed, pts))


def triangulate(ring, uv):
    # Reject a triangulation unless all measured segments occur exactly
    # once. Even one extra vertex on a seam can introduce a T-junction.
    tri = Delaunay(uv).simplices
    # In exact arithmetic a projected straight line stays straight. Qhull
    # can return zero-area hull slivers along those connector samples.
    limit = 64 * np.finfo(float).eps * np.ptp(uv, axis=0).max() ** 2
    p = uv[tri]
    tri = tri[cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) > limit]
    tri = tri[inside(ring, np.mean(uv[tri], axis=1))]
    a, b = tri.ravel(), np.roll(tri, -1, axis=1).ravel()
    pairs, count = np.unique(np.sort(np.column_stack((a, b)), axis=1), axis=0, return_counts=True)
    given = {tuple(r) for r in pairs[count == 1]}
    target = {tuple(sorted((i, (i + 1) % len(ring)))) for i in range(len(ring))}
    if given != target or np.any(count > 2) or len(tri) != 2 * len(uv) - len(ring) - 2:
        raise ValueError("Tessellation does not match the measured boundary")
    return tri


def hessian(u, t):
    # For piecewise affine triangles the jump of the gradient across
    # a shared edge is perpendicular to it. Weight its square by the
    # edge length over the mean height to the opposite vertices.
    p = u[t]
    area = cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    w = np.roll(p, -1, axis=1) - np.roll(p, 1, axis=1)
    grad = w[:, :, ::-1] * [-1, 1] / area[:, None, None]
    if np.min(area) <= 0:
        raise ValueError("Degenerate triangle in survey chart")
    a = t.ravel()
    b = np.roll(t, -1, axis=1).ravel()
    key = np.minimum(a, b) * np.int64(len(u)) + np.maximum(a, b)
    order = np.argsort(key)
    adj = np.where(np.diff(key[order]) == 0)[0]
    i, j = order[adj], order[adj + 1]
    normal = (u[a[i]] - u[b[i]])[:, ::-1] * [-1, 1]
    left, right = i // 3, j // 3
    normal *= np.sqrt(2 / (area[left] + area[right]))[:, None]
    col = np.column_stack((t[left], t[right]))
    data = np.einsum("nk,njk->nj", normal, np.concatenate((grad[left], -grad[right]), axis=1))
    row = np.repeat(np.arange(len(adj)), 6)
    H = coo_matrix((data.ravel(), (row, col.ravel())), shape=(len(adj), len(u))).tocsr()
    return H.T @ H


def fit(chart, depth, edges, step):
    """Boundary loop first, then interior anchor points."""
    ring = chart[:edges]
    if not np.all(inside(ring, chart[edges:])):
        raise ValueError("Anchor outside survey boundary")
    x = points(ring, chart[edges:], step)
    t = triangulate(ring, x)
    A = hessian(x, t)
    n = len(chart)
    z = 1.0 / depth
    inv = np.r_[z, spsolve(A[n:, n:], -A[n:, :n] @ z)]
    if not np.isfinite(inv).all() or inv.min() <= 0:
        raise ValueError("Nonphysical sheet solution")
    return x, 1.0 / inv, t


def frames(x, t, eyes):
    # Area-weighted vertex normals with winding toward the reference eye.
    g = x[t]
    n = np.cross(g[:, 2] - g[:, 0], g[:, 1] - g[:, 0])
    normals = np.zeros_like(x)
    for indices in t.T:
        np.add.at(normals, indices, n)
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    n /= np.linalg.norm(n, axis=1, keepdims=True)
    # A vertex on the far side of the eye plane is fine after free look.
    # Reject any fold seen within the operating volume of the survey.
    depth = dot(n, g[:, 0])
    margin = np.min(eyes @ n.T - depth[None, :])
    if not np.isfinite(normals).all() or not (margin > 0):
        raise ValueError("Fold in interpolated shell")
    return normals, margin
