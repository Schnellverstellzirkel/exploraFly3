#!/usr/bin/env python3
"""Locate same-level lake channels by N50 polygon topology.

Read 10 m terrain observations and output a sparse list of conditioned
height samples, in the same east/north row order as research/geology.
See README.md for source, licence, confidence tests and limitations.
"""
from collections import Counter
import math
from pathlib import Path
import re
import sys
import zipfile

import numpy as np


BASE = Path('.cache/lanes')
CENTRES = {'olden': (379200, 6845000), 'fjord': (397000, 6879200)}


def connectors(place):
    with zipfile.ZipFile(BASE / f'{place}.zip') as z:
        [file] = [f for f in z.namelist() if f.endswith('N50Arealdekke_SOSI.sos')]
        data = z.read(file).decode('utf-8-sig').replace('\r', '')
    assert '...ORIGO-NØ 0 0\n' in data and '...ENHET 0.01\n' in data
    assert '...KOORDSYS 22\n' in data
    lakes, rivers = {}, {}
    for part in data.split('\n.FLATE ')[1:]:
        desc = part.split('\n..NØ')[0]
        attrs = dict(re.findall(r'^\.\.(\S+) +(.+)$', desc, re.M))
        refs = [int(k) for k in re.findall(r':-?(\d+)', desc)]
        number = int(desc.split(':')[0])
        if attrs['OBJTYPE'] == 'Innsjø' and attrs.get('HØYDE'):
            for k in refs:
                lakes[k] = (number, int(attrs['HØYDE']))
        elif attrs['OBJTYPE'] == 'Elv':
            rivers[number] = refs
    joins = {}
    for number, river in rivers.items():
        edges = [k for k in river if k in lakes]
        if (len(edges) == 2 and lakes[edges[0]][0] != lakes[edges[1]][0]
                and lakes[edges[0]][1] == lakes[edges[1]][1]):
            joins[number] = edges
    print(place, len(rivers), 'river polygons,', len(joins), 'same-level connectors')
    if not joins:
        return
    selected = set(k for number in joins for k in rivers[number])
    boundaries = {}
    for part in data.split('\n.KURVE ')[1:]:
        k = int(part.split(':', 1)[0])
        if k not in selected:
            continue
        desc, _, coords = part.partition('\n..NØ')
        attrs = dict(re.findall(r'^\.{2,}(\S+) +(.+)$', desc, re.M))
        if (attrs['OBJTYPE'] == 'InnsjøElvSperre' or
                (attrs['OBJTYPE'] == 'ElveKant'
                 and int(attrs.get('NØYAKTIGHET', '2500')) <= 500)):
            boundaries[k] = [(int(x)*.01, int(y)*.01)
                             for y, x in re.findall(r'^(\d+) (\d+)', coords, re.M)]
    for number, edges in joins.items():
        if all(k in boundaries for k in rivers[number]):
            yield ([boundaries[k] for k in rivers[number]],
                   [boundaries[k] for k in edges], lakes[edges[0]][1])


def scan(boundary, e, n):
    # All rings together. Even-odd parity handles holes regardless of winding.
    lines = [(a, b) for r in boundary for a, b in zip(r, r[1:])]
    ys = [y for ring in boundary for x, y in ring]
    for j in range(math.ceil((min(ys)-n)/10.), math.ceil((max(ys)-n)/10.)):
        north = n + 10*j
        hits = sorted(x + (north-y)*(u-x)/(v-y)
                      for (x,y), (u,v) in lines if (y > north) != (v > north))
        if len(hits) % 2:
            raise ValueError('Open water outline')
        for left, right in zip(hits[::2], hits[1::2]):
            for i in range(math.ceil((left-e)/10.), math.ceil((right-e)/10.)):
                yield i+2048, j+2048


def lake_level(grid, border, expected, e, n):
    # Estimate the old elevation reference independently at each portal.
    x, y = np.mean(border, axis=0)
    i = round((x-e)/10.)+2048
    j = round((y-n)/10.)+2048
    block = grid[j-10:j+11, i-10:i+11].ravel()
    modes = Counter(h for h in block if abs(h-expected) < 2.)
    if not modes:
        return None
    h, count = modes.most_common(1)[0]
    return float(h) if count >= .08*len(block) else None


def main():
    joins = [entry for place in ['4651_Stryn', '1525_Stranda'] for entry in connectors(place)]
    geology = Path(sys.argv[1]) if len(sys.argv)>1 else Path('.cache/geology')
    for island, (e,n) in CENTRES.items():
        source = np.memmap(f'.cache/terrain/{island}.f32', np.float32, 'r', shape=(4096,4096))
        fused = np.memmap(geology / f'{island}-h.f32', np.float32, 'r', shape=(4096,4096))
        changed = {}
        for boundary, borders, expected in joins:
            sites = list(scan(boundary, e, n))
            if not sites or not all(1024<i<3072 and 1024<j<3072 for i,j in sites):
                continue
            h, k = [lake_level(source, b, expected, e, n) for b in borders]
            if h is None or k is None or abs(h-k)>.03:
                continue
            level = (h+k)*.5
            new = {(i,j):level for i,j in sites if .01 < fused[j,i]-level <= 2.}
            dropped = [fused[j,i]-level for i,j in new]
            print(island, len(sites), 'mapped samples,',len(new),'updated at',level,
                  'mean and max cut',np.mean(dropped) if dropped else 0.,max(dropped,default=0.))
            changed.update(new)
        output = BASE / f'{island}-channels.tsv'
        with output.with_suffix('.tmp').open('w') as stream:
            for (i,j),z in sorted(changed.items()):
                print(f'{i}\t{j}\t{z:.4f}',file=stream)
        output.with_suffix('.tmp').replace(output)


if __name__ == '__main__':
    main()
