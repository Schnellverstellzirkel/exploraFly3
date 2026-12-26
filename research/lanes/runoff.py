#!/usr/bin/env python3
"""Extract open N50 watercourses as continuous, local chains with accuracy."""
from collections import Counter
import math
from pathlib import Path
import re
import zipfile


ROOT = Path('.cache/lanes')
CENTRES = {'olden': (379200, 6845000), 'fjord': (397000, 6879200)}


def chains(place):
    with zipfile.ZipFile(ROOT / f'{place}.zip') as z:
        [file] = [f for f in z.namelist() if f.endswith('N50Arealdekke_SOSI.sos')]
        data = z.read(file).decode('utf-8-sig').replace('\r', '')
    assert '...ORIGO-NØ 0 0\n' in data and '...ENHET 0.01\n' in data
    assert '...KOORDSYS 22\n' in data
    for part in data.split('\n.KURVE ')[1:]:
        desc, sep, coords = part.partition('\n..NØ')
        if not sep or '..OBJTYPE ElvBekk\n' not in desc:
            continue
        attrs = dict(re.findall(r'^\.{2,}(\S+) +(.+)$', desc, re.M))
        kind = int(attrs['VANNBR'])
        assert kind in (2, 3)
        xy = [(int(x)*.01, int(y)*.01) for y, x in
              re.findall(r'^(-?\d+) +(-?\d+)', coords, re.M)]
        assert len(xy) >= 2
        yield kind, int(attrs.get('NØYAKTIGHET', '2500'))*.01, xy


def main():
    streamlines = [entry for place in ['4651_Stryn', '1525_Stranda'] for entry in chains(place)]
    for name, (e,n) in CENTRES.items():
        lengths, focus = Counter(), Counter()
        out = ROOT / f'{name}.water'
        with out.with_suffix('.water.tmp').open('w') as stream:
            for kind, accuracy, xy in streamlines:
                points = [(x-e,y-n) for x,y in xy]
                if not any(max(abs(x),abs(y))<19500 for x,y in points):
                    continue
                print(kind, f'{accuracy:.2f}',len(points),file=stream)
                for x,y in points:
                    print(f'{x:.2f} {y:.2f}',file=stream)
                for (x,y),(u,v) in zip(points,points[1:]):
                    length = math.hypot(u-x,v-y)
                    lengths[kind,accuracy] += length
                    if name=='fjord' and -7400<x<-6800 and -4900<y<-4000:
                        focus[kind,accuracy] += length
        out.with_suffix('.water.tmp').replace(out)
        for group, values in [('full',lengths), ('near',focus)]:
            print(name,group, {k:round(v) for k,v in values.items()})


if __name__ == '__main__':
    main()
