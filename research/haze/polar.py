"""Sensitivity bounds for an ideal photographic polarizer. Diagnostic only.

Unpolarized aerosol, diffuse, and surface terms. The single molecular
scattering term uses the ideal Rayleigh phase matrix. The smooth-water
check independently shows why an optical filter cannot be applied only
to the air term. Equalized exposure throughout.
"""
from pathlib import Path
import csv
import sys
import numpy as np
from spectral import trace, inputs, coefficients, EXTERNAL

UP = np.array([0., 0., 1.])


def unit(x):
    return x / np.linalg.norm(x)


def olden():
    # Optical geometry of the test pose in engine/views.hpp.
    a, e, b, fov = np.deg2rad([184.782, -12.6264, -1.8058, 47.392755])
    x = np.array([np.cos(a), -np.sin(a), 0.])
    forward = np.cross(UP, x)*np.cos(e) + UP*np.sin(e)
    right = x*np.cos(b)-np.cross(x, forward)*np.sin(b)
    up = np.cross(right, forward)

    def ray(i, j):
        pixel = 2*np.tan(.5*fov)/786
        return unit(forward+pixel*((i+.5-640)*right-(j+.5-393)*up))
    return ray, up


def modulation(ray, source, axis, p):
    s = unit(np.cross(ray, source))
    projected = unit(axis - np.dot(axis, ray)*ray)
    return 1.+p*(2*np.dot(s, projected)**2-1.)


def audit(geometry, log):
    names = []
    secondary = {}
    for line in Path(log).read_text().splitlines():
        terms = line.split()
        if len(terms) == 1:
            names.append(terms[0])
        if terms and terms[0] in ('weighted', 'secondary'):
            secondary[names[-1]] = float(terms[-1])*.001
    ray, axis = olden()
    _, _, bins, ozone = inputs()
    profile = (.005328, 0., 1.2, .9, .8)
    coeff = coefficients(np.array([680., 550., 440.]), bins, ozone, *profile[:3])
    print('Path, scattering angle, ideal DOLP, B ×1000 (unfiltered, min, camera up, max)')
    with open(geometry, newline='') as csvfile:
        for record in csv.DictReader(csvfile):
            if record['point'] != '0':
                continue
            r = ray(int(record['x']), int(record['y']))
            source = np.array([float(record['sun_'+d]) for d in 'xyz'])
            c = np.dot(r, source)
            assert abs(c-float(record['dot_sun'])) < 1e-6
            assert abs(source[2]-np.sin(np.deg2rad(51.))) < 1e-6
            dolp = (1.-c*c)/(1.+c*c)
            d = float(record['km'])
            light = trace(d, r[2], float(record['h0_km']), c, profile, coeff, 40)*EXTERNAL
            # The three apertures were independently verified as sunlit.
            base = secondary[record['path']] + light[1, 2]
            gain = modulation(r, source, axis, dolp)
            values = base + light[0, 2]*np.array([1., 1.-dolp, gain, 1.+dolp])
            print(record['path'], f'{np.rad2deg(np.arccos(c)):.2f}° {100*dolp:.2f}%',
                  *(round(float(q), 4) for q in values*1000.))
    for x, y in ((625, 640), (610, 355)):
        r = ray(x, y)
        ci = -r[2]
        n = 4./3.
        ct = np.sqrt(1.-(1.-ci*ci)/(n*n))
        rs = ((ci-n*ct)/(ci+n*ct))**2
        rp = ((ct-n*ci)/(ct+n*ci))**2
        p = (rs-rp)/(rs+rp)
        gain = modulation(r, UP, axis, p)
        print(f'Water {x},{y}: Rs={rs:.4f}, Rp={rp:.4f}, '
              f'ideal DOLP={100*p:.2f}%, relative reflected sky after filter={gain:.3f}')


if __name__ == '__main__':
    audit(*sys.argv[1:])
