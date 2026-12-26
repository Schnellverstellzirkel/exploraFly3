"""Fit one continuous vertical alignment to NVDB's surface-road graph."""

import sys
import numpy as np
from scipy import sparse
from scipy.sparse.linalg import spsolve
from scipy.ndimage import map_coordinates
from source import ROOT, CENTRES, PLACES, curves, profile, Widths


def graph(name, widths):
    # All callers get the exact same 1 cm XY rounding as the road material.
    ox, oy = CENTRES[name]
    shift = 34.05 if name == "olden" else 2.5
    lines = []
    for place in PLACES:
        for attrs, xy, heights in curves(place, True, True):
            w, kind = profile(attrs)
            priority = ["walk", "gravel", "paved", "highway"].index(kind)
            p = [
                (round(x - ox, 2), round(y - oy, 2), z - shift)
                for (x, y), z in zip(xy, heights)
            ]
            for (x, y, z), (u, v, h) in zip(p, p[1:]):
                if (
                    max(abs(x), abs(y), abs(u), abs(v)) > 20000
                    or (x - u) ** 2 + (y - v) ** 2 < 0.025**2
                ):
                    continue
                measured = (
                    widths.at(x + ox, y + oy, u + ox, v + oy) if priority else None
                )
                lines.append((x, y, z, u, v, h, measured or w, priority))
    seg = np.array(lines)
    p = seg[:, :3]
    q = seg[:, 3:6]
    count = np.ceil(np.linalg.norm((q - p)[:, :2], axis=1) / 4.0).astype(int)
    # Densify long tangents and join endpoints, including through junctions.
    index = np.repeat(np.arange(len(count)), count)
    delta = ((q - p) / count[:, None])[index]
    # Form each internal station from ONE expression. Adding delta to a
    # rounded start can split a shared half-centimetre joint in two.
    k = (np.arange(len(index)) + np.repeat(count - count.cumsum(), count))[:, None]
    verts = np.vstack([p[index] + delta * k, p[index] + delta * (k + 1)])
    xy, inverse = np.unique(verts[:, :2].round(2), axis=0, return_inverse=True)
    mask = np.isfinite(verts[:, 2])
    z = np.bincount(inverse[mask], weights=verts[mask, 2], minlength=len(xy))
    z /= np.maximum(1, np.bincount(inverse[mask], minlength=len(xy)))
    return (
        xy,
        z,
        np.split(inverse, 2),
        seg[index, 6:],
        np.bincount(inverse[mask], minlength=len(xy)) > 0,
    )


def solve(name, widths):
    xy, z, (i, j), attr, known = graph(name, widths)
    n = len(z)
    base = (
        np.fromfile(ROOT / (name + ".base"), "<u2", 4096**2).reshape(4096, 4096) / 16.0
        - 128.0
    )
    surface = map_coordinates(base, xy[:, ::-1].T / 10.0 + 2048, order=1)
    # Reject missing heights, alternate datums, and unsupported vertical jumps.
    valid = known & (np.abs(z - surface) < 4.5)
    z = np.where(valid, z, surface)
    bank = np.zeros(len(i))
    if name == "olden":
        survey = np.fromfile(ROOT / "olden.raw", "<f4").reshape(4096, 4096)
        anchor = xy - [2800.5, 1000.5]

        def observe(v):
            return map_coordinates(survey, v[:, ::-1].T, order=1, cval=np.nan) - 34.05

        lidar = observe(anchor)
        z = np.where(np.abs(lidar - surface) < 8.0, lidar, z)
        along = xy[j] - xy[i]
        mid = (anchor[j] + anchor[i]) * 0.5
        normal = (
            np.column_stack((-along[:, 1], along[:, 0]))
            / np.linalg.norm(along, axis=1)[:, None]
        )
        # Use the central two metres of lidar. The shoulder itself is often a ditch.
        tilt = (observe(mid + normal) - observe(mid - normal)) * 0.5
        bank = np.clip(np.nan_to_num(tilt), -0.055, 0.055)
    d = np.maximum(1.0, np.linalg.norm(xy[i] - xy[j], axis=1))
    importance = np.choose(attr[:, 1].astype(int), [0.28, 1.0, 2.0, 4.0])
    length = d * importance
    wt = 0.5 * (
        np.bincount(i, weights=length, minlength=n)
        + np.bincount(j, weights=length, minlength=n)
    )
    edge = sparse.coo_matrix(
        (np.r_[-1.0 / d, 1.0 / d], (np.tile(np.arange(len(i)), 2), np.r_[i, j])),
        shape=(len(i), n),
    ).tocsr()
    # Penalize changes of grade along through roads. Prefer the larger pair
    # at junctions. Side branches share the height but can leave at a slope.
    links = [[] for _ in xy]
    for k, (a, b) in enumerate(zip(i, j)):
        links[a].append((b, k, 1))
        links[b].append((a, k, -1))
    turns = []
    for a, items in enumerate(links):
        if len(items) < 2:
            continue

        def score(pair):
            (b, l, _), (c, r, _) = pair
            return (
                min(importance[l], importance[r]),
                -np.dot(xy[b] - xy[a], xy[c] - xy[a]) / (d[l] * d[r]),
            )

        left, right = max(
            ((u, v) for k, u in enumerate(items) for v in items[k + 1 :]), key=score
        )
        turns.append((*left[1:], *right[1:]))
    l, sl, r, sr = np.array(turns).T
    bend = edge[l].multiply(sl[:, None]) + edge[r].multiply(sr[:, None])
    smooth = np.choose(attr[:, 1].astype(int), [3.0, 4.0, 6.0, 10.0])
    radius = np.minimum(smooth[l], smooth[r])
    stiff = np.minimum(importance[l], importance[r]) * radius**4 / (0.5 * (d[l] + d[r]))
    base_matrix = (bend.T @ sparse.diags(stiff) @ bend).tocsc()
    limit = np.choose(attr[:, 1].astype(int), [0.35, 0.24, 0.155, 0.112])
    h = z.copy()
    for _ in range(5):
        # Robust position loss and a quadratic penalty for excessive grade.
        w = wt * np.clip(0.55 / np.maximum(np.abs(h - z), 1e-8), 0.4, 1.0)
        grade = edge @ h
        over = length * 350.0 * (np.abs(grade) > limit) * valid[i] * valid[j]
        normal = (
            base_matrix
            + edge.T @ sparse.diags(2.5 * length + over) @ edge
            + sparse.diags(w)
        )
        h = spsolve(normal, w * z + edge.T @ (over * np.sign(grade) * limit))
    print(
        name,
        "stations",
        n,
        "observed",
        valid.sum(),
        "p50/95/99 |Z-DTM|",
        np.percentile(abs(h - surface), [50, 95, 99]),
        "grade",
        np.percentile(abs(edge @ h), [50, 95, 99]),
    )
    points = np.column_stack([xy, h])
    np.column_stack((points[i], points[j], attr, bank)).astype("<f4").tofile(
        ROOT / (name + ".profiles")
    )


if __name__ == "__main__":
    widths = Widths(ROOT)
    for region in sys.argv[1:] or CENTRES:
        solve(region, widths)
