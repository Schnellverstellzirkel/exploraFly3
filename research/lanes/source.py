#!/usr/bin/env python3
"""Extract road centrelines from open Norwegian surveys. See README for the credit."""
from collections import Counter
import math
from pathlib import Path
import re
import zipfile

from pyproj import Transformer

from widths import Widths


ROOT = Path('.cache/lanes')
CENTRES = {'olden': (379200, 6845000), 'fjord': (397000, 6879200)}
PLACES = ['4651_Stryn', '1525_Stranda']
CRS = Transformer.from_crs(25833, 25832, always_xy=True)


def curves(place, nv, with_heights=False):
    """SOSI curves use North East [height] in centimetres."""
    with zipfile.ZipFile(ROOT / f'{place}{"-nv" if nv else ""}.zip') as z:
        tail = 'NVDBVegnett_SOSI.sos' if nv else 'N50Samferdsel_SOSI.sos'
        [file] = [f for f in z.namelist() if f.endswith(tail)]
        data = z.read(file).decode('utf-8-sig').replace('\r', '')
    assert '...ORIGO-NØ 0 0\n' in data and '...ENHET 0.01\n' in data
    assert f'...KOORDSYS {23 if nv else 22}\n' in data
    for part in data.split('\n.KURVE ')[1:]:
        desc, sep, coords = part.partition('\n..NØ')
        attrs = dict(re.findall(r'^\.{2,}(\S+) +(.+)$', desc, re.M))
        assert sep and attrs['OBJTYPE'] == 'Veglenke'
        # Use the z-coded national road network for driveable roads and
        # N50 for paths and tractor tracks, which NVDB covers only in part.
        t = attrs['TYPEVEG']
        if nv:
            if t not in ('bilveg', 'kanalveg', 'gsv', 'gangveg', 'rkj'):
                continue
        elif t not in ('traktorveg', 'sti'):
            continue
        if attrs.get('MEDIUM', 'T') != 'T' or attrs.get('VEGFASE', 'V') != 'V':
            continue
        xy = [(int(x)*.01, int(y)*.01) for y, x in
              re.findall(r'^(-?\d+) +(-?\d+)', coords, re.M)]
        assert len(xy) >= 2
        if nv:
            xy = list(zip(*CRS.transform(*zip(*xy))))
        if with_heights:
            heights = [int(h)*.01 if h else math.nan for h in
                       re.findall(r'^-?\d+ +-?\d+(?: +(-?\d+))?', coords, re.M)]
            if not nv or len(heights) != len(xy):
                raise ValueError(f'No vertical survey for {attrs["LOKALID"]}')
            yield attrs, xy, heights
        else:
            yield attrs, xy


def profile(a):
    t = a['TYPEVEG']
    if t == 'sti':
        return (.85 if a.get('RUTEMERKING') == 'JA' else .65), 'trail'
    if t == 'traktorveg':
        return 2.75, 'track'
    if t in ('gsv', 'gangveg'):
        return 2.5, 'walk'
    k = a.get('VEGKATEGORI')
    if k in ('P', 'S'):
        return 3.25, 'gravel'
    if k == 'K' or t in ('kanalveg', 'rkj') or '#' not in a.get('FELTOVERSIKT', ''):
        return 4., 'paved'
    return (5.5 if k == 'F' else 6.5), 'highway'


def main():
    widths = Widths(ROOT)
    roads = [(a, xy) for p in PLACES for n in (False, True) for a, xy in curves(p, n)]
    for name, (e, n) in CENTRES.items():
        lengths = Counter()
        near = Counter()
        out = ROOT / (name + '.tsv')
        calibrated = ROOT / (name + '-metric.tsv')
        measured = Counter()
        with out.with_suffix('.tmp').open('w') as stream, calibrated.with_suffix('.tmp').open('w') as measured_out:
            for a, xy in roads:
                w, material = profile(a)
                points = [(round(x-e, 2), round(y-n, 2)) for x, y in xy]
                for (x, y), (u, v) in zip(points, points[1:]):
                    if max(abs(x), abs(y), abs(u), abs(v)) > 20000:
                        continue
                    length = math.hypot(u-x, v-y)
                    if length < .025:
                        continue
                    lengths[material] += length
                    if (name == 'olden' and 2800 < x < 6896 and 1000 < y < 5096 or
                            name == 'fjord' and -9000 < x < -5000 and -5400 < y < -1000):
                        near[material] += length
                    print(f'{x:.2f}\t{y:.2f}\t{u:.2f}\t{v:.2f}\t{w:.2f}\t{material}', file=stream)
                    measured_w = widths.at(x+e,y+n,u+e,v+n) if material in ('highway', 'paved', 'gravel') else None
                    if measured_w is not None:
                        measured[material] += length
                    print(f'{x:.2f}\t{y:.2f}\t{u:.2f}\t{v:.2f}\t{measured_w or w:.2f}\t{material}', file=measured_out)
        out.with_suffix('.tmp').replace(out)
        calibrated.with_suffix('.tmp').replace(calibrated)
        for group, values in [('full', lengths), ('core', near), ('measured', measured)]:
            print(name, group, {k: round(v) for k, v in values.items()})


if __name__ == '__main__':
    main()
