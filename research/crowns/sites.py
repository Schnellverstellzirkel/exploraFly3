"""Measure clearance against the village reservations and optional driveway centre lines."""
from pathlib import Path
import math
import sys
import numpy as np
from scipy.spatial import cKDTree

trees = np.fromfile(sys.argv[1], dtype='<u2,<u2,u1,u1', offset=12)
x, y, _, r = (trees[k].astype(float) for k in trees.dtype.names)
centres = np.column_stack((2800+(x+.5)/16, 1000+(y+.5)/16))
r /= 32
index = cKDTree(centres)
invalid, minima = [set() for _ in range(3)], [float('inf')]*3
counts = [0]*3
for row in Path(sys.argv[2]).read_text().splitlines():
    cx, cy, angle, length, width, approach = map(float, row.split())
    kind = int(approach)
    counts[kind] += 1
    ids = np.asarray(index.query_ball_point((cx, cy), .5*math.hypot(length, width)+32), int)
    if not len(ids):
        continue
    dx, dy = (centres[ids] - (cx, cy)).T
    c, s = math.cos(angle), math.sin(angle)
    u = np.maximum(0, abs(c*dx+s*dy)-length*.5)
    v = np.maximum(0, abs(c*dy-s*dx)-width*.5)
    gap = np.hypot(u, v) - r[ids]*(.085 if kind else 1)
    minima[kind] = min(minima[kind], gap.min())
    invalid[kind].update(ids[gap < (.5 if kind else .25)])

if len(sys.argv) > 3:
    for row in Path(sys.argv[3]).read_text().splitlines():
        counts[2] += 1
        x0, y0, x1, y1, width = map(float, row.split()[:5])
        dx, dy = x1-x0, y1-y0
        ids = np.asarray(index.query_ball_point(((x0+x1)*.5, (y0+y1)*.5),
                                                .5*(math.hypot(dx, dy)+width)+32), int)
        if not len(ids):
            continue
        x, y = (centres[ids] - (x0, y0)).T
        u = np.clip((x*dx+y*dy)/max(1e-8, dx*dx+dy*dy), 0, 1)
        gap = np.hypot(x-u*dx, y-u*dy) - width*.5 - r[ids]*.085
        minima[2] = min(minima[2], gap.min())
        invalid[2].update(ids[gap < .5-1e-6])

for label, n, gap, bad in zip(['landings', 'door approaches', 'driveways'],counts,minima,invalid):
    if n:
        print(f'{label} {n} min gap {gap:.4f} m · {len(bad)} conflicting crowns')
if any(invalid):
    raise SystemExit(1)
