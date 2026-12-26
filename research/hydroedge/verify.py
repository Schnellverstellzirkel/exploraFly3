#!/usr/bin/env python3
"""Compare terrain triangle cuts with NVE hydrography in survey coordinates.

Input .tab files contain zero crossings from tests/hydroedge_intersection.cpp.
Input .r16 files contain decoded 4096² terrain grids at 10 metre intervals.
Only the two Oldevatnet polygons are used. Connectors are absent from this
reference and the mapped edges are themselves survey approximations.
"""

from pathlib import Path
import argparse
import json

import numpy as np
from scipy.spatial import cKDTree

CENTRE = (379200, 6845000)
BASINS = {1805, 27288}


def outline(path):
    doc = json.loads(path.read_text())
    if doc["spatialReference"]["wkid"] != 25832:
        raise ValueError("Expected ETRS89 / UTM 32N")
    shapes = [f for f in doc["features"] if f["attributes"]["vatnlnr"] in BASINS]
    if len(shapes) != 2:
        raise ValueError("Missing either half of the surveyed lake")
    return [np.array(p) - CENTRE for f in shapes for p in f["geometry"]["rings"]]


def edge_samples(a, b, step):
    delta = b - a
    n = np.ceil(np.linalg.norm(delta, axis=1) / step).astype(int)
    edge = np.repeat(np.arange(len(n)), n)
    starts = np.repeat(np.cumsum(n) - n, n)
    t = (np.arange(len(edge)) + 0.5 - starts) / n[edge]
    return a[edge] + delta[edge] * t[:, None], edge


def polyline(rings):
    parts = []
    for ring in rings:
        p = edge_samples(ring[:-1], ring[1:], .25)[0]
        if len(p):
            parts.append(p)
    return np.concatenate(parts)


def mesh_cuts(raw, bounds, step):
    # Prepass triangles have the main diagonal from southwest to northeast.
    lo, hi = [np.clip(np.floor(x / 10 + 2048).astype(int), 0, 4095) // step * step
              for x in bounds]
    grid = raw[lo[1]:hi[1]+1:step, lo[0]:hi[0]+1:step].astype(float) - 2048
    groups = []
    for tri in (((0, 0), (1, 0), (1, 1)), ((0, 0), (1, 1), (0, 1))):
        offsets = np.array(tri)
        h = np.stack([grid[y:grid.shape[0]-1+y, x:grid.shape[1]-1+x] for x, y in tri])
        y, x = np.nonzero((h.max(axis=0) > 0) & (h.min(axis=0) <= 0))
        c = h[:, y, x]
        i, e = np.nonzero((c > 0).T != (np.roll(c, -1, axis=0) > 0).T)
        f = (e + 1) % 3
        t = c[e, i] / (c[e, i] - c[f, i])
        positions = np.column_stack((x, y))[i] + offsets[e] + t[:, None] * (offsets[f] - offsets[e])
        groups.append(((positions * step + lo - 2048) * 10).reshape(-1, 2, 2))
    return np.vstack(groups)


def summarise(distance):
    q = np.percentile(distance, [50, 90, 99])
    return " ".join(f"{z:6.2f}" for z in q)


def grid_report(path, points):
    raw = np.fromfile(path, "<u2").reshape(4096, 4096)
    bounds = points.min(axis=0) - 480, points.max(axis=0) + 480
    print(path, "spacing / NVE to mesh p50 p90 p99 / change from previous spacing p50 p90 p99 (m)")
    previous = None
    for step in (1, 2, 4, 8, 16):
        cuts = mesh_cuts(raw, bounds, step)
        samples = edge_samples(cuts[:, 0], cuts[:, 1], .25)[0]
        tree = cKDTree(samples)
        distances, _ = tree.query(points)
        # Include queries in the same footprint as the camera audit,
        # leaving a margin for nearest cuts just across its boundaries.
        use = ((samples >= points.min(axis=0) - 100) &
               (samples <= points.max(axis=0) + 100)).all(axis=1)
        current = samples[use]
        change = ""
        if previous is not None:
            finer, fine_tree = previous
            forward = tree.query(finer)[0]
            backward = fine_tree.query(current)[0]
            change = summarise(np.concatenate((forward, backward)))
        print(f"{step*10:4d}", summarise(distances), change)
        previous = current, tree


def project_report(path, points):
    table = np.loadtxt(path, ndmin=2)
    a, b = table[:, 1:3], table[:, 3:5]
    mid = (a + b) * .5
    use = ((mid >= points.min(axis=0) - 100) & (mid <= points.max(axis=0) + 100)).all(axis=1)
    cuts = table[use]
    samples, index = edge_samples(cuts[:, 1:3], cuts[:, 3:5], .25)
    distance, _ = cKDTree(points).query(samples)
    tangents = cuts[:, 1:3] - cuts[:, 3:5]
    angle = np.degrees(np.arctan2(tangents[:, 1], tangents[:, 0]))
    axial = np.abs((angle + 22.5) % 45 - 22.5) < 3
    pinned = cuts[:, 10] < .05
    print(path, "view to NVE metres and cut fractions, time / p50 p90 p99 / grid / pinned")
    for key in [None] + list(np.unique(cuts[:, 0])):
        selected = np.ones(len(cuts), dtype=bool) if key is None else cuts[:, 0] == key
        k = selected[index]
        name = "all" if key is None else f"{key/240.:g}s"
        print(f"{name:4}", summarise(distance[k]), f"{axial[index[k]].mean():.3f}",
              f"{pinned[index[k]].mean():.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--survey", type=Path, default=Path(".cache/geology/NVE-shapes.json"))
    parser.add_argument("files", type=Path, nargs="+")
    args = parser.parse_args()
    points = polyline(outline(args.survey))
    for path in args.files:
        if path.suffix == ".r16":
            grid_report(path, points)
        else:
            project_report(path, points)


if __name__ == "__main__":
    main()
