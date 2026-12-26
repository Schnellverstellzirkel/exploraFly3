#!/usr/bin/env python3
"""Read NVDB grade-separated road barriers and terminal observations."""
import json
import math
from pathlib import Path
import re


BASE=Path('.cache/lanes/low')
CENTRE=(379200,6845000)
MATERIALS={'Stålskinne m/trestolper':'timber', 'Stålskinne m/stålstolper':'steel',
           'Stålskinne m/sigma stålstolper':'sigma', 'Betong, plasstøpt':'concrete',
           'Brurekkverk, stål u/føringsskinne':'bridge', 'Stålskinne festet på mur/vegg':'wall'}


def records(kind):
    data=json.loads((BASE/f'area{kind}.json').read_text())
    if data['metadata']['returnert']>=data['metadata']['sidestørrelse']:
        raise ValueError('Additional NVDB pages required')
    for o in data['objekter']:
        props={p['id']:p.get('verdi') for p in o.get('egenskaper',[])}
        g=o['geometri']
        if not g.get('egengeometri',False) or g.get('srid') !=5972:
            continue
        coords=[tuple(float(f)-c for f,c in zip(p.split(),CENTRE))
                 for p in re.search(r'\(([^()]+)\)',g['wkt'])[1].split(',')]
        yield o['id'],props,coords


def main():
    ends=[(points[0],p.get(1096,'')) for _,p,points in records(14)]
    def ramp(xy):
        dist,kind=min((math.dist(xy,q),k) for q,k in ends)
        return int(dist<1.5 and kind.startswith('Nedføring i bakken'))
    with (BASE/'barriers.tsv').open('w') as stream:
        for id,p,points in records(5):
            mat=MATERIALS[p[1089]]
            spacing=p.get(1567,4. if mat=='timber' else 2.)
            print(id,mat,spacing,ramp(points[0]),ramp(points[-1]),len(points),file=stream)
            for x,y in points:
                print(f'{x:.3f}\t{y:.3f}',file=stream)


if __name__=='__main__':
    main()
