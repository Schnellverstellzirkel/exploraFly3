#!/usr/bin/env python3
"""Stage NVDB longitudinal marking and paving evidence alongside the dry network."""
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import re


BASE = Path('.cache/lanes')
OUT = BASE / 'v02'
CENTRES = {'olden': (379200, 6845000), 'fjord': (397000, 6879200)}
# Each four-profile group shares a shader material. Codes only affect paint
# or pavement, never the source centre, width, clearance or simplification.
KEEP, PLAIN, DASH, DASH_WIDE, EDGE, WARN, WARN_WIDE, DIVIDE, DOUBLE = range(9)


def observations(name):
    for page in range(16):
        data = json.loads((OUT / f'{name}{page}.json').read_text())
        if len(data['objekter']) != data['metadata']['returnert']:
            raise ValueError(f'Incomplete {name} page')
        for record in data['objekter']:
            p = {r['id']: r.get('verdi') for r in record['egenskaper']}
            geom = record['geometri']
            if geom['srid'] != 5972:
                raise ValueError('Expected DTM datum in zone 32')
            if not geom['wkt'].startswith(('LINESTRING', 'MULTILINESTRING')):
                continue
            if name == 'pavement':
                # Historical oil gravel surfaces are ambiguous. A pavement
                # observation here must explicitly mention asphalt.
                if 'asfalt' not in p.get(1216, '').lower():
                    continue
                tag = ('asphalt', False)
            else:
                use, colour = p.get(4520), p.get(1295)
                kind = p.get(1152, '')
                wide = p.get(4514, .10) >= .15
                if use == 'Kantlinje' and colour == 'Hvit' and '(1012.2)' in kind:
                    tag = ('dash', wide)
                elif use == 'Kantlinje' and colour == 'Hvit' and '(1012.1)' in kind:
                    tag = ('edge', wide)
                elif use == 'Midtlinje' and colour == 'Gul':
                    if '(1006.4-SS)' in kind:
                        tag = ('double', wide)
                    elif '(1000-F)' in kind:
                        tag = ('divide', wide)
                    elif '(1002-V)' in kind or '(1006.1-' in kind:
                        tag = ('warn', wide)
                    else:
                        continue
                else:
                    continue
            for part in re.findall(r'\(([^()]+)\)', geom['wkt']):
                points = [tuple(map(float, s.split()[:2])) for s in part.split(',')]
                for a, b in zip(points, points[1:]):
                    yield tag, a, b
        if data['metadata']['returnert'] < data['metadata']['sidestørrelse']:
            return
    raise ValueError(f'Unexpected {name} page count')


class Survey:
    def __init__(self):
        self.by_cell = defaultdict(list)
        for name in ('pavement', 'paint'):
            for tag, (x, y), (u, v) in observations(name):
                length = math.hypot(u-x, v-y)
                if length < .01:
                    continue
                entry = x, y, (u-x)/length, (v-y)/length, length, tag
                for i in range(math.floor((min(x,u)-.10)/16), math.ceil((max(x,u)+.10)/16)):
                    for j in range(math.floor((min(y,v)-.10)/16), math.ceil((max(y,v)+.10)/16)):
                        self.by_cell[i,j].append(entry)

    def match(self, x, y, u, v):
        px, py = (x+u)*.5, (y+v)*.5
        dx, dy = u-x, v-y
        required_dot = math.hypot(dx, dy)*.985
        tags = {}
        for ax, ay, ux, uy, length, (tag, wide) in self.by_cell.get((int(px/16),int(py/16)), ()):
            if abs(dx*ux + dy*uy) < required_dot:
                continue
            rx, ry = px-ax, py-ay
            t = max(0., min(length, rx*ux+ry*uy))
            if (rx-t*ux)**2 + (ry-t*uy)**2 < .10**2:
                tags[tag] = wide or tags.get(tag, False)
        return tags


def profile(kind, width, tags):
    # Two sides of the same alignment may have different edge records.
    # A recorded centre overrides a short opening in the near-side edge.
    if 'double' in tags:
        return DOUBLE
    if 'warn' in tags:
        return WARN_WIDE if tags['warn'] else WARN
    if 'divide' in tags:
        return DIVIDE
    if 'edge' in tags:
        return EDGE
    if 'dash' in tags:
        return DASH_WIDE if tags['dash'] else DASH
    if kind == 'highway':
        return WARN if width >= 6. else DASH
    return PLAIN if 'asphalt' in tags or kind == 'paved' else KEEP


def convert(survey, island):
    e, n = CENTRES[island]
    name = island + ('-bridge' if island == 'olden' else '-metric') + '.tsv'
    output = OUT / name
    report, codes = Counter(), Counter()
    with (BASE / name).open() as source, output.with_suffix('.tmp').open('w') as dest:
        for row in source:
            *q, kind = row.split()
            x, y, u, v, width = map(float, q)
            code = KEEP
            if kind in ('highway', 'gravel', 'paved'):
                dist = math.hypot(u-x, v-y)
                tags = survey.match(x+e,y+n,u+e,v+n)
                code = profile(kind, width, tags)
                codes[code] += dist
                if kind == 'highway':
                    report['highway'] += dist
                    if tags.keys() - {'asphalt'}:
                        report['longitudinal'] += dist
                    if ('edge' in tags) != ('dash' in tags):
                        report['one edge type'] += dist
                        if ('edge' in tags) != (width >= 6.):
                            report['width inference wrong'] += dist
                elif kind == 'gravel' and code != KEEP:
                    report['private upgraded'] += dist
            print(row.rstrip(), code, sep='\t', file=dest)
    output.with_suffix('.tmp').replace(output)
    print(island, {k:round(v) for k,v in report.items()}, 'metres')
    print(island, {k:round(v) for k,v in sorted(codes.items())}, 'metres per profile')


if __name__ == '__main__':
    survey = Survey()
    for name in CENTRES:
        convert(survey, name)
