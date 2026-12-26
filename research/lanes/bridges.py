#!/usr/bin/env python3
"""Extract measured beam spans wholly inside the 1 m Olden survey."""
import json
import math
from pathlib import Path
import re


BASE = Path('.cache/lanes')
CENTRE = 379200, 6845000


def load():
    src = json.loads((BASE / 'bridges.json').read_text())
    if src['metadata']['returnert'] >= src['metadata']['sidestørrelse']:
        raise ValueError('Bridge API response is paginated, refresh all pages first.')
    for obj in src['objekter']:
        props = {p['id']: p['verdi'] for p in obj['egenskaper']}
        if (props.get(1263) != 'Vegbru' or props.get(11317, '').strip() != 'Trafikkert'
                or not props.get(9182, '').startswith(('Stålbjelkebru', 'Bjelkeelem.bru'))):
            continue
        geom = obj['geometri']
        if geom['srid'] != 5972 or not geom['wkt'].startswith('LINESTRING'):
            continue
        points = [tuple(float(q)-c for q, c in zip(r.split(), CENTRE))
                  for r in re.search(r'\((.+)\)', geom['wkt'])[1].split(',')]
        if len(points) < 2 or not all(2840 < x < 6856 and 1040 < y < 5056 for x, y in points):
            continue
        (x, y), (u, v) = points[0], points[-1]
        length = props[1313]
        if abs(length - math.hypot(u-x,v-y)) > 1.5 or not (8 <= length < 64):
            continue
        yield [obj['id'], x, y, u, v, length, props[1971], props[13015],
               int(props[1404] == 'Stål')]


def trim(spans, stream, dest):
    """Clip the ground ribbons back from decks and their raised approaches."""
    clipped = 0.
    for row in stream:
        x, y, u, v, w, kind = row.split()
        if kind != 'highway':
            dest.write(row)
            continue
        x, y, u, v, w = map(float, [x, y, u, v, w])
        first, last = 0., 1.
        length = math.hypot(u-x, v-y)
        for _, a, b, c, d, metres, _, width, _ in spans:
            dx, dy = c-a, d-b
            mag = math.hypot(dx, dy)
            dx, dy = dx/mag, dy/mag
            sx, sy = x-(a+c)*.5, y-(b+d)*.5
            travel = (u-x)*dx + (v-y)*dy
            if abs(travel) < .80*length:
                continue
            along = sx*dx + sy*dy
            t = max(0., min(1., -along/travel))
            cross = (sx+t*(u-x))*dy - (sy+t*(v-y))*dx
            if abs(cross) > .5*width:
                continue
            # Account for the round end-cap and the compacted verge.
            guard = .5*(metres+w) + 2.
            low, high = sorted([(-guard-along)/travel, (guard-along)/travel])
            if low <= first < high:
                first = min(high, last)
            elif low < last <= high:
                last = max(low, first)
            elif first < low < high < last:
                raise ValueError('Ground route crosses an entire surveyed deck')
        clipped += (1.-last+first)*length
        if first == 0. and last == 1.:
            dest.write(row)
        elif (last-first)*length >= .03:
            print(f'{x+first*(u-x):.2f}\t{y+first*(v-y):.2f}\t'
                  f'{x+last*(u-x):.2f}\t{y+last*(v-y):.2f}\t{w:.2f}\t{kind}', file=dest)
    print(f'{clipped:.2f} metres of road ends replaced by 3D approaches')


if __name__ == '__main__':
    spans = sorted(load())
    with (BASE / 'bridges.tsv').open('w') as stream:
        for record in spans:
            print(record[0], *(f'{q:.3f}' for q in record[1:-1]), record[-1], file=stream)
    with (BASE / 'olden-metric.tsv').open() as source, (BASE / 'olden-bridge.tsv').open('w') as output:
        trim(spans, source, output)
