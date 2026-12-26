#!/usr/bin/env python3
"""Independent footprint clearances in metres against neighbours and survey roads."""
from collections import defaultdict
from copy import copy
from math import cos, sin
from pathlib import Path
import sys


class Footprint:
    def __init__(self, row):
        self.x, self.y, t, length, width, self.eave, peak, self.kind = map(float, row.split())
        self.a, self.b = length / 2, width / 2
        self.u = cos(t), sin(t)
        self.v = -sin(t), cos(t)

    def landing(self):
        dwelling = 111 <= self.kind <= 159 or 161 <= self.kind < 181 or 520 <= self.kind <= 539
        if not dwelling or self.a < 2.64 or self.eave < 1.97:
            return None
        # Enclose all six risers, both rails and the widest canopy.
        extra = copy(self)
        extra.a, extra.b = 1.43, 2.45 / 2
        extra.x -= self.v[0] * (self.b + extra.b)
        extra.y -= self.v[1] * (self.b + extra.b)
        return extra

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
    landings = [(i, box) for i, item in enumerate(items) if (box := item.landing())]
    clashes = 0
    for n, (i, box) in enumerate(landings):
        clashes += sum(box.separation(other) < 0 for j, other in enumerate(items) if i != j)
        clashes += sum(box.separation(other) < 0 for _, other in landings[:n])
    print(len(landings), 'entry envelopes,', clashes, 'intersections with other structures')
    conflicts = hits + clashes
    if len(sys.argv) > 2:
        # Bound both endpoints of each road segment. A long segment can
        # cross a footprint even when its endpoints lie outside the survey.
        boxes = items + [box for _, box in landings]
        west = min(a.x - a.span(1, 0) for a in boxes) - 100
        east = max(a.x + a.span(1, 0) for a in boxes) + 100
        south = min(a.y - a.span(0, 1) for a in boxes) - 100
        north = max(a.y + a.span(0, 1) for a in boxes) + 100
        roads = []
        for entry in Path(sys.argv[2]).read_text().splitlines():
            *values, kind = entry.split()
            x, y, x1, y1, width = map(float, values)
            r = width / 2
            if (max(x, x1) + r >= west and min(x, x1) - r <= east and
                    max(y, y1) + r >= south and min(y, y1) - r <= north):
                roads.append(((x, y, x1, y1, width), kind))
        classes = defaultdict(list)
        for i, item in enumerate(items):
            clearance, kind = min((item.road(*points), k) for points, k in roads)
            classes[kind].append(clearance)
            if clearance < 0:
                print(f'House {i + 1} ({item.x:.1f}, {item.y:.1f}) vs {kind} gap {clearance:.2f} m')
                conflicts += 1
        entries = 0
        for i, box in landings:
            clearance = min(box.road(*points) for points, _ in roads)
            if clearance < 0:
                print(f'Entry {i + 1} vs road gap {clearance:.2f} m')
                entries += 1
        conflicts += entries
        print(len(landings), 'entry envelopes,', entries, 'intersections with roads')
        for k, values in classes.items():
            print(k, sum(v < 0 for v in values), 'of', len(values), 'roofs intersect road polygon')
    if conflicts:
        raise SystemExit(f'{conflicts} placement conflicts')
