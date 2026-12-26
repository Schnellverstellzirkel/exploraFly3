#!/usr/bin/env python3
"""Compare one- and two-level tile directories for bounded ground-clearance queries."""
from collections import Counter
import math
from pathlib import Path
import sys

folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.cache/villages')
roofs = [line.split()[:5] for line in (folder / 'olden.tsv').read_text().splitlines()]
entries = [line.split()[:5] for line in (folder / 'entry.tsv').read_text().splitlines()
           if line.split()[-1] == '0']


def span(boxes):
    return math.prod(max(axis) - min(axis) + 1 for axis in zip(*boxes))


for step in [8, 16, 24, 32, 48, 64, 96, 128]:
    hits = Counter()
    for row in roofs + entries:
        x, y, angle, length, width = map(float, row)
        x += 20480
        y += 20480
        c, s = abs(math.cos(angle)), abs(math.sin(angle))
        rx, ry = .5 * (c * length + s * width) + 8.01, .5 * (s * length + c * width) + 8.01
        for i in range(math.floor((x - rx) / step), math.floor((x + rx) / step) + 1):
            for j in range(math.floor((y - ry) / step), math.floor((y + ry) / step) + 1):
                hits[i, j] += 1
    count = sum(hits.values())
    directory = span(hits)
    costs = []
    for group in (1, 2, 4, 8):
        pages = {(i // group, j // group) for i, j in hits}
        blocks = len(pages) * group * group if group > 1 else 0
        costs.append((span(pages) + blocks) * 4 + count * 12)
    work = sum(n*n for n in hits.values()) / count
    print(f'{step:3} m {len(hits):4} active {directory:6} cells, {count:4} records, '
          f'peak {max(hits.values()):2} weighted {work:4.1f}, bytes {costs}')
