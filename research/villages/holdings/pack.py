#!/usr/bin/env python3
"""Build a sparse land-use and gable survey for both Norwegian islands."""

from collections import Counter, defaultdict
import hashlib
import math
import struct
import subprocess
import sys

import numpy as np

from fetch import cache, here, towns
from survey import registrations

sys.path.insert(0, str(here.parents[1] / 'plots'))
from contours import fields

centres = ((397000, 6879200), (379200, 6845000))
pitch = 8
side = 40960 // pitch
classes = {
    'DyrketMark': 1,
    'Tettbebyggelse': 2,
    'Myr': 3,
    'Gravplass': 3,
    'SportIdrettPlass': 3,
    'Golfbane': 3,
    'Lufthavn': 3,
    'Rullebane': 3,
    'Alpinbakke': 3,
    'Industriområde': 4,
    'Steinbrudd': 5,
}


def zones():
    # Coordinates are integer centimetres in the N50 source. Intersect
    # every ring of a compound polygon with each row of cell centres.
    grids = [np.zeros((side, side), np.uint8) for _ in centres]
    step = pitch * 100
    for town in towns:
        path = cache / f'{town}.zip'
        for name, kind in classes.items():
            for _, segments in fields(path, name.encode()):
                cuts = defaultdict(list)
                for (x, y), (a, b) in segments:
                    if b < y:
                        x, y, a, b = a, b, x, y
                    for j in range((y + step//2 - 1)//step, (b + step//2 - 1)//step):
                        cross = x + (a - x) * ((j + .5) * step - y) / (b - y)
                        cuts[j].append(math.ceil(cross / step - .5))
                for j, xs in cuts.items():
                    xs.sort()
                    if len(xs) % 2:
                        raise ValueError(f'Unclosed {name} row')
                    for grid, (east, north) in zip(grids, centres):
                        row = j - north // pitch + side // 2
                        if 0 <= row < side:
                            west = east // pitch - side // 2
                            for a, b in zip(xs[::2], xs[1::2]):
                                if a < west + side and b > west:
                                    strip = grid[row, max(0, a - west):b - west]
                                    np.maximum(strip, kind, out=strip)
    return grids


def spans(grid):
    # Row-major, disjoint, right endpoint exclusive. Omit unmarked runs.
    for j in range(side):
        row = np.r_[0, grid[j], 0].astype('u1')
        if not row.any():
            continue
        x = np.flatnonzero(row[:-1] != row[1:])
        for a, b in zip(x, x[1:]):
            code = row[a + 1]
            if code:
                yield struct.pack('<4H', j, a, b, code)


def family(kind):
    if 111 <= kind < 160:
        return 0
    if kind in (241, 231, 239):
        return 1
    if 161 <= kind < 181 or 520 <= kind < 540:
        return 2
    if kind in (183, 245):
        return 4
    return 3


def roofs(points, fits, centre):
    # A failed fit is evidence against an intact roof. Only sites without
    # a measurement can use the procedural templates as a fallback.
    for key in points:
        east, north, kind = key
        x, y = east / 100. - centre[0], north / 100. - centre[1]
        if max(abs(x), abs(y)) > 20050:
            continue
        use = family(kind)
        theta = a = b = h = rise = 0
        if key in fits:
            w, s, valid, group, px, py, angle, length, width, eave, slope = fits[key]
            if use != group:
                raise ValueError(f'Family mismatch at {key}')
            if not valid:
                continue
            x, y = w + px - centre[0], s + py - centre[1]
            theta = round(angle * 32768 / math.pi) & 65535
            a, b = round(length * 4), round(width * 4)
            h, rise = round(eave * 16), round(slope * 16)
            if not (12 <= a <= 255 and 10 <= b <= 255 and
                    12 <= h <= 255 and 1 <= rise <= min(255, b * 3)):
                continue
        seed = (east * 73856093 ^ north * 19349663) & 0xffffffff
        seed = ((seed ^ (seed >> 16)) * 0x7feb352d) & 0xffffffff
        variant = (seed ^ (seed >> 15)) & 255
        yield struct.pack('<iiH6B', round(x * 64), round(y * 64), theta, a, b, h, rise, use, variant)


def build():
    points = registrations()
    fits = {tuple(map(int, row[:3])): row[3:14] for row in np.loadtxt(cache / 'fits.tsv')}
    if not fits.keys() <= set(points):
        raise ValueError('Roof observations from another registration set')
    counts, sections = [], []
    for centre, grid in zip(centres, zones()):
        rows = list(spans(grid))
        sites = list(roofs(points, fits, centre))
        print(centre, 'area in cells', np.bincount(grid.ravel()), 'spans', len(rows),
              'measured', Counter(r[14] for r in sites if r[10]),
              'points', Counter(r[14] for r in sites if not r[10]))
        counts.extend((len(rows), len(sites)))
        sections.extend(rows)
        sections.extend(sites)
    data = struct.pack('<4s4I', b'EFZ1', *counts) + b''.join(sections)
    packed = subprocess.check_output(['zstd', '-q', '-16', '--single-thread', '--check',
                                      f'--stream-size={len(data)}', '-c'], input=data)
    target = cache / 'holdings.efz'
    target.write_bytes(packed)
    print(target, len(data), len(packed), hashlib.sha256(packed).hexdigest())


if __name__ == '__main__':
    build()
