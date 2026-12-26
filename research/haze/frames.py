"""Measure unchanged output pixels of the complete engine, including Fresnel filtering."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from score import errors, vector


def measure(prefix):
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
    for argument in sys.argv[1:]:
        measure(Path(argument))
