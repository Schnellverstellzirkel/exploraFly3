"""Measure unchanged output pixels of the complete engine, including Fresnel filtering."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image
from score import AREAS, PHOTOS, errors, vector


def measure(prefix, compare_olden=False):
    def read(name):
        return np.asarray(Image.open(Path(str(prefix)+'-'+name+'.png')))[:, :, :3]

    mask = read('mask')
    water = mask[:, :, 2] > 128
    ground = water | (mask[:, :, 1] > 128)
    old = read('legacy')
    common = read('common')
    packed = read('packed')
    clipped = read('clipped')
    poison = read('poison')
    target = read('oracle')
    print(prefix, 'ground', int(ground.sum()), 'water', int(water.sum()),
          'RMS |p50| |p95| |p99| max in display codes')

    def metric(name, a, b, take):
        if take.any():
            d = errors(a[take].astype(float), b[take].astype(float))
            print(name, vector(d, 4))
    metric('shared profile − legacy', common, old, ground)
    metric('packing − shared profile', packed, common, ground)
    metric('clipping − full depth', clipped, packed, ground)
    differences = np.abs(clipped.astype(int)-packed.astype(int))
    if np.any(differences):
        print('Differing channels', int(np.count_nonzero(differences)), 'examples y,x,c',
              np.argwhere(differences)[:8].tolist())
    assert differences.max() <= 1, 'Unexpected contribution from below terrain'
    assert np.abs(poison.astype(int)-packed.astype(int)).max() <= 1, 'Culled region was read'
    if compare_olden:
        jpeg = next(Path('.codex-attachments').glob('**/' + PHOTOS['olden']))
        photo = np.asarray(Image.open(jpeg))[:, :, :3].astype(float)
        assert photo.shape == old.shape, 'This comparison needs native Olden frames'
        fields = [('Field', 'olden', 323, 682, 55, 30), ('Pasture', 'olden', 296, 624, 34, 15)]
        regions = [AREAS[i] for i in (1, 4, 5, 9)] + fields
        print('Olden full-crop MAE against photo, RGB codes')
        print('Region /', ' / '.join(v[0] for v in regions))
        for mode in ('legacy', 'common', 'small', 'nearby'):
            diff = np.abs(read(mode)-photo)
            print(mode, vector([diff[y:y+h, x:x+w].mean() for _, _, x, y, w, h in regions], 3))
    if not water.any():
        return
    wet = water & np.any(clipped != target, axis=2)
    print('water pixels changed by correcting finite path', wet.sum(), f'{wet.sum()/water.sum():.1%}')
    for name in ('clipped', 'one', 'two', 'four', 'eight', 'small', 'large'):
        if not Path(str(prefix)+'-'+name+'.png').is_file():
            continue
        frame = read(name)
        metric(name+' − reference over water', frame, target, water)
        metric(name+' − reference changed subset', frame, target, wet)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compare-olden', action='store_true',
                        help='compare all native Olden apertures for an HAZE_SOURCE=1 run')
    parser.add_argument('prefix', nargs='+', type=Path)
    args = parser.parse_args()
    for argument in args.prefix:
        measure(argument, args.compare_olden)
