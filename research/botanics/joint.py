"""Measure access to the direct beam conditional on a clear view ray.

Read tests/botanicslod.cpp paired shadow-map measurements. Estimate one
shared weight on a subset of directions, then project its sky integral.
"""
from pathlib import Path

import numpy as np

from model import foliage_spectra, hot, observations, sky_crown, spread, weights

directory = Path('.cache/botanics/pair')


def access(d, p):
    # Chord distance d in [0,2]. The collinear limits are exact.
    shoot = hot / (hot + d)
    crown = spread / (spread + d)
    return np.maximum(0., 1 - .25*d*d) * (shoot + p * (crown - shoot))


def calibration(data):
    q, d = data['predicted'], data['delta']
    base = q + (1 - q) * access(d, 0)
    slope = (1 - q) * (access(d, 1) - access(d, 0))
    return np.clip(slope @ (data['observed'] - base) / (slope @ slope), 0., 1.)


def validate(data, p):
    q, d = data['predicted'], data['delta']
    y, flux = data['observed'], data['full']
    product = hot / (hot + d) * spread**2 / (spread**2 + d**2)
    print('samples', len(d), 'minimum aligned measured visibility', y[d == 0].min())
    for name, estimate in [('unconditional', q), ('product', q + (1-q)*product),
                           ('conditional', q + (1-q)*access(d, p))]:
        e = estimate - y
        print(name, 'visibility RMS %.6f, bias %+.6f, relative Y error %.6f' %
              (np.mean(e**2)**.5, e.mean(), np.linalg.norm(e * flux)/np.linalg.norm(y * flux)))


def reduce_sky(p):
    # Fit the part of isotropic incident sky that shares the view path.
    x = np.arange(1024) + .5
    z = 2 * x / len(x) - 1
    v = np.mod(x * .569840296, 1.)
    azimuth = 2 * np.pi * np.mod(x * .754877666, 1.)
    n = v*z + np.sqrt((1 - v*v) * (1 - z*z)) * np.cos(azimuth)
    r, t = foliage_spectra(observations())
    optics = np.stack((r @ weights.T, t @ weights.T)).reshape(2, 9)
    rows = np.array([sky_crown(*entry, joint=lambda d: access(d, p))
                     for entry in zip(v, z, n)]) @ optics
    sky, extra = rows[:, 0], rows[:, 1]
    basis = np.stack((np.ones(len(v)), z), axis=1)
    a = (basis[:, None, :] * sky[:, :, None]).reshape(-1, 2)
    coeff = np.linalg.lstsq(a, extra.ravel(), rcond=None)[0]
    e = sky * (basis @ coeff)[:, None] - extra
    print('joint sky coefficients', coeff, 'peak', abs(e).max())
    print('relative to unoccluded sky, ignored %.6f, projected %.6f' %
          (np.linalg.norm(extra)/np.linalg.norm(sky), np.linalg.norm(e)/np.linalg.norm(sky)))
    # Integrate the directional gradient in branchSun under isotropic light.
    # Both orientations of the original normal occur on double-sided cards.
    n = 2 * v - 1
    signed = z*n + np.sqrt((1 - z*z) * (1 - n*n)) * np.cos(azimuth)
    entry = n - 2 * np.minimum(0., signed) * z
    rows = np.array([sky_crown(abs(vs), zs, es, joint=lambda d: access(d, p),
                               gradient=(vs, ns))
                     for vs, zs, es, ns in zip(signed, z, entry, n)]) @ optics
    sky, gradient = rows[:, 0], rows[:, 2]
    h = signed - n*z
    plane = 1 - n*n - 2 * np.minimum(0., signed) * h
    basis = np.stack((plane, h, n*z, n*entry, n), axis=1)
    a = (basis[:, None, :] * sky[:, :, None]).reshape(-1, basis.shape[1])
    coeff = np.linalg.lstsq(a, gradient.ravel(), rcond=None)[0]
    e = sky * (basis @ coeff)[:, None] - gradient
    print('gradient coefficients', coeff, 'peak', abs(e).max())
    print('relative to unoccluded sky per unit slope, ignored %.6f, projected %.6f' %
          (np.linalg.norm(gradient)/np.linalg.norm(sky), np.linalg.norm(e)/np.linalg.norm(sky)))


def verify_sky(shape, size):
    rows = load(f'{shape}{size}', 6*3)
    print(shape, 'integrated hemisphere at', size)
    baseline = 'unscaled' if shape == 'short' else 'baked'
    for mode in (baseline, 'scalar', 'projected', 'integrated'):
        e = rows[mode] - rows['visible']
        print(mode, 'relative RMS %.6f, bias %+.6f' %
              (np.linalg.norm(e)/np.linalg.norm(rows['visible']), e.mean()))


def load(name, count=4*33*3):
    data = np.genfromtxt(directory / f'{name}.csv', delimiter=',', names=True)
    if len(data) != count or not all(np.isfinite(data[c]).all() for c in data.dtype.names):
        raise ValueError(f'Incomplete paired measurements for {name}')
    return data


if __name__ == '__main__':
    grids = [load('train128'), load('train256')]
    training = [g[np.isin(g['sza'], [40, 80])] for g in grids]
    p = calibration(np.concatenate(training))
    print('weight, by size', [calibration(g) for g in training], 'pooled', p)
    for size, data in zip((128, 256), grids):
        print('held out at', size)
        validate(data[np.isin(data['sza'], [20, 60])], p)
    print('independent source angles at 384, yaw 83°')
    validate(load('check384'), p)
    reduce_sky(p)
    for shape in ('sky', 'short'):
        for size in (128, 256):
            verify_sky(shape, size)
