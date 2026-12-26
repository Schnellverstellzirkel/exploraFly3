"""Compare unmodified reference pixels with engine probes. No image output.

Old one-channel Reinhard response is used only to describe the scale of
linear-light changes in familiar units. Raw HDR and the actual print pass
frame are retained separately. The JPEG exposure and curve are unknown.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

FIELDS = ('path', 'light', 'air', 'trans', 'shared', 'sharedT', 'old', 'oldT',
          'molecular', 'aerosol', 'coast', 'secondary', 'direct', 'candidate',
          'candidateT', 'candidate2')
PHOTOS = {'olden': '1000154371.jpg', 'vatn': '1000154367.jpg', 'tafjord': '1000154368.jpg'}
AREAS = json.loads(Path('research/matching/areas.json').read_text())


def legacy(c):
    x = 12 * np.maximum(0., c)
    y = x / (1. + x)
    return 255 * np.where(y < .0031308, 12.92 * y, 1.055 * y ** (1 / 2.4) - .055)


def vector(x, places=1):
    return ' '.join(f'{v:.{places}f}' for v in x)


def samples(file):
    with open(file, 'rb') as f:
        w, h, stride, steps, mirrored = map(int, np.fromfile(f, np.uint32, 5))
        v = np.fromfile(f, np.float32).reshape(-1, len(FIELDS), 4).astype(float)
    cols = list(range(0, w, stride))
    rows = list(range(0, h, stride))
    x, y = np.meshgrid(cols, rows)
    keep = v[:, 1, 3] != 0
    v = v[keep]
    assert np.isfinite(v).all(), 'non-finite sample'
    data = {field: v[:, i, :3] for i, field in enumerate(FIELDS)}
    data.update(x=x.ravel()[keep], y=y.ravel()[keep],
                height=v[:, 0, 3], material=v[:, 1, 3],
                ground=v[:, 2, 3], phase=v[:, 3, 3],
                sun=v[:, 4, 3], terrain=v[:, 5, 3], cloud=v[:, 6, 3],
                eye=v[:, 7, 3], level=v[:, 8, 3], start=v[:, 9, 3])
    return data, (w, h, stride, steps, mirrored)


def cropped(s, region, tag, frame):
    photo = np.asarray(Image.open(next(Path('.codex-attachments').glob(
        '**/' + PHOTOS[region]))))[:, :, :3]
    actual = np.asarray(Image.open(frame))[:, :, :3]
    print('area N km surface_sun% path_sun% terrain% cloud% | photo, engine, air, shared_air, molecular RGB/255'
          ' | HDR, air, R_direct, M_direct, coast_direct, secondary, shared_air × 1000')
    ranges = [(i, *spec) for i, spec in enumerate(AREAS)]
    ranges += [(16, 'Water640', 'olden', 487, 636, 280, 8)]
    ranges += [(17, 'Field', 'olden', 323, 682, 55, 30), (18, 'Field', 'olden', 296, 624, 34, 15)]
    for i, name, pose, x, y, w, h in ranges:
        if pose != region:
            continue
        take = ((s['x'] >= x) & (s['x'] < x+w) &
                (s['y'] >= y) & (s['y'] < y+h))
        if i in (4, 5, 11, 13) or name == 'Water640':
            take &= s['material'] >= 2
        else:
            take &= s['material'] == 1
        if not np.any(take):
            continue
        x, y = s['x'][take], s['y'][take]
        displayed = [photo[y, x], actual[y, x]]
        displayed.extend(legacy(s[k][take]) for k in ('air', 'shared', 'molecular'))
        linear = [s[k][take] * 1000 for k in (
            'light', 'air', 'molecular', 'aerosol', 'coast', 'secondary', 'shared')]
        values = [np.mean(s[k][take])*100 for k in ('ground', 'sun', 'terrain', 'cloud')]
        print(f'{tag} {i} {take.sum()} {s["path"][take,0].mean():.3f} {vector(values)}',
              '|', ' / '.join(vector(np.mean(a, axis=0)) for a in displayed),
              '|', ' / '.join(vector(np.mean(a, axis=0), 3) for a in linear))


def errors(a, b):
    # Absolute RMS, p50, p95, p99 and max over rays and channels.
    d = (a - b).ravel()
    return [np.sqrt(np.mean(d*d)), *np.percentile(np.abs(d), [50, 95, 99, 100])]


def summarize(data, tag, candidate=False, split=False, alt=False):
    air = data['air']
    t = data['trans']
    surface = (data['light']-air) / np.maximum(t, 1e-8)
    ref = 'shared' if candidate or tag.endswith('-mirror') or alt else 'old'
    refair = data[ref]
    reft = data[ref+'T']
    if candidate:
        air = data['candidate']
        t = data['candidateT']
    compare = [('L×1000', air*1000, refair*1000), ('T%', t*100, reft*100),
               ('display', legacy(surface*t + air), legacy(surface*reft + refair))]
    cases = [('all', np.ones(len(air), dtype=bool))]
    if split:
        cases += [('short', data['path'][:, 0] < .25),
                  ('shadowed', data['sun'] < .5),
                  ('mixed', (data['sun'] > .01) & (data['sun'] < .99)),
                  ('clear', data['sun'] >= .99),
                  ('sunward', data['phase'] >= .9),
                  ('water', data['candidate2'][:,0] > .5)]
    for name, take in cases:
        if not np.any(take):
            continue
        print(f'{tag} {ref} {name} {take.sum()}',
              ' | '.join(k + ' ' + vector(errors(a[take], b[take]), 4)
                         for k, a, b in compare))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('paths', nargs='+', type=Path, help='Prefix used by haze')
    parser.add_argument('--areas', action='store_true')
    parser.add_argument('--split', action='store_true')
    parser.add_argument('--shared', action='store_true')
    parser.add_argument('--candidate', action='store_true')
    parser.add_argument('--converge', type=Path)
    args = parser.parse_args()
    print('Error RMS, |p50|, |p95|, |p99|, |peak| in linear radiance ×1000, '
          'T percentage points, and legacy display code values')
    for prefix in args.paths:
        for ext in ('', '-mirror'):
            base = str(prefix)+ext
            tag = prefix.name+ext
            s, (w, h, pitch, steps, reflected) = samples(base+'.bin')
            if not len(s['x']):
                continue
            if args.areas and not reflected:
                region = prefix.name.split('-')[0]
                cropped(s, region, tag, str(prefix)+'.png')
            summarize(s, tag, args.candidate, args.split, args.shared)
            if args.converge:
                high, (u, v, p, count, m) = samples(str(args.converge)+ext+'.bin')
                assert (w, h, pitch, reflected) == (u, v, p, m)
                assert np.array_equal(s['x'], high['x']) and np.array_equal(s['y'], high['y'])
                print(f'{tag} convergence {steps}→{count}', ' | '.join(
                    k + ' ' + vector(errors(s[k]*f, high[k]*f), 5)
                    for k, f in [('old', 1000), ('oldT', 100), ('shared', 1000), ('sharedT', 100)]))


if __name__ == '__main__':
    main()
