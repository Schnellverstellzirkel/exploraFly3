#!/usr/bin/env python3
"""Independent footprint clearances in metres against neighbours and survey roads."""
from collections import defaultdict
from math import cos, sin
from pathlib import Path
import sys


class Footprint:
    def __init__(self, row):
        self.x, self.y, t, length, width, eave, peak, self.kind = map(float, row.split())
        self.a, self.b = length / 2, width / 2
        self.u = cos(t), sin(t)
        self.v = -sin(t), cos(t)

    def span(self, x, y):
        return self.a * abs(x * self.u[0] + y * self.u[1]) + self.b * abs(x * self.v[0] + y * self.v[1])

    def separation(self, other):
        dx, dy = self.x - other.x, self.y - other.y
        return max(abs(dx * x + dy * y) - self.span(x, y) - other.span(x, y)
                   for x, y in (self.u, self.v, other.u, other.v))

    def road(self, x0, y0, x1, y1, width):
        # SAT for line segment vs oriented box, expanded by half width.
        dx, dy = x1 - x0, y1 - y0
        length = max(1e-8, (dx * dx + dy * dy) ** .5)
        cx, cy = .5 * (x0 + x1) - self.x, .5 * (y0 + y1) - self.y
        return max(abs(cx * x + cy * y) - self.span(x, y) - .5 * (abs(dx * x + dy * y) + width)
                   for x, y in (self.u, self.v, (dy / length, -dx / length)))


if __name__ == '__main__':
    items = list(map(Footprint, Path(sys.argv[1]).read_text().splitlines()))
    hits = 0
    for i, a in enumerate(items):
        for j, b in enumerate(items[:i]):
            clearance = a.separation(b)
            if clearance < .5:
                print(f'House {i + 1} ({a.x:.1f}, {a.y:.1f}) vs {j + 1} ({b.x:.1f}, {b.y:.1f}) gap {clearance:.2f} m')
            hits += clearance < 0
    print(len(items), 'footprints,', hits, 'intersections')
    if len(sys.argv) > 2:
        roads = []
        for entry in Path(sys.argv[2]).read_text().splitlines():
            *values, kind = entry.split()
            x, y, x1, y1, width = map(float, values)
            if 2600 < x < 7200 and 800 < y < 5300:
                roads.append(((x, y, x1, y1, width), kind))
        classes = defaultdict(list)
        for i, item in enumerate(items):
            clearance, kind = min((item.road(*points), k) for points, k in roads)
            classes[kind].append(clearance)
            if clearance < 0:
                print(f'House {i + 1} ({item.x:.1f}, {item.y:.1f}) vs {kind} gap {clearance:.2f} m')
        for k, values in classes.items():
            print(k, sum(v < 0 for v in values), 'of', len(values), 'roofs intersect road polygon')
