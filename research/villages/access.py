#!/usr/bin/env python3
"""Project entry walls and landings into Olden coordinates for neighbouring surveys.

Use decoded rows from villages-pack for the original building type, indexed
from one in the same order as the packed roofs. Positions are centre-relative
metres. Box angles are radians from east, positive counterclockwise.
"""
from pathlib import Path
import math
import struct
import sys

folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('.cache/villages')
asset = Path(sys.argv[2]) if len(sys.argv) > 2 else Path('assets/olden.efb')
data = asset.read_bytes()
magic, count, region, reserved = struct.unpack_from('<4I', data)
rows = (folder / 'olden.tsv').read_text().splitlines()
if (magic, count, region, reserved) != (0x31424645, len(rows), 1, 0) or len(data) != 16 + 16 * count:
    raise ValueError('Mismatched Olden survey')

access, exclusions = [], []


def emit(dst, *fields):
    dst.append('\t'.join(str(v) if isinstance(v, int) else f'{v:.8f}' for v in fields) + '\n')


def snorm(v):
    return round(v * 32767) / 32767.


for item, row in enumerate(rows, 1):
    east, north, turn, length, width, eave, rise, use, variant = struct.unpack_from(
        '<iiH6B', data, item * 16)
    x, y = east / 64., north / 64.
    q = row.split()
    if [float(q[c]) for c in (0, 1, 3, 4)] != [x, y, length * .25, width * .25]:
        raise ValueError(f'Unmatched decoded footprint {item}')
    kind = int(q[-1])
    angle = turn * math.tau / 65536.
    ux, uy = snorm(math.cos(angle)), snorm(math.sin(angle))
    home = use == 0 or use == 2
    a, b = length * .125, width * .125
    nx, ny = (uy, -ux) if home else (ux, uy)
    r = b if home else a
    wall = r - snorm(.29 / 8) * 8
    has_steps = home and a >= 2.64 and eave / 16 >= 1.97
    outer = r + (2.45 if has_steps else 0)
    opening = 1.07 if home else 2 * min((b - .29) * .78, 2.1)
    emit(access, item, kind, x + nx * wall, y + ny * wall, nx, ny,
         x + nx * outer, y + ny * outer, opening)
    # First flag means physical landing. The second keeps adjacent trunks
    # outside a short approach to the doorway, while allowing overhead foliage.
    if has_steps:
        emit(exclusions, x + nx * (r + 1.225), y + ny * (r + 1.225),
             angle, 2.86, 2.45, 0)
    depth = .85 if home else 2.0
    emit(exclusions, x + nx * (outer + depth * .5), y + ny * (outer + depth * .5),
         angle if home else angle + math.pi * .5, opening + .38, depth, 1)

(folder / 'access.tsv').write_text(''.join(access))
(folder / 'entry.tsv').write_text(''.join(exclusions))
print(f'{count} entrances, {len(exclusions) - count} landings')
