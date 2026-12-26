"""Independent direct in-scattering, with 1 nm sampling of 10 nm irradiance and ozone data.

The observer and physical tables are external research inputs. See README.md
for provenance and the retrieval commands. No game code or pixels are needed
once paths.comp has measured the lengths and directions in the scene.
"""
from pathlib import Path
import math
import re
import sys
import numpy as np
from score import AREAS, samples, legacy, vector

ROOT = Path('.cache/haze')
SUN = math.sin(math.radians(51.))
RADIUS = 6371.
EXTERNAL = np.array([1., .982, .965])
XYZ_TO_LINEAR = np.array([[3.2404542, -1.5371385, -.4985314],
                          [-.9692660, 1.8760108, .0415560],
                          [.0556434, -.2040259, 1.0572252]])


def inputs():
    source = (ROOT / 'irradiance.txt').read_text()

    def table(key):
        raw = re.search(key + r'\[48\]\s*=\s*\{([^}]+)\}', source).group(1)
        arr = np.fromstring(raw, sep=',')
        assert len(arr) == 48
        return arr

    solar = table('kSolarIrradiance')
    ozone = table('kOzoneCrossSection')
    obs = np.loadtxt(ROOT / 'observer.csv', delimiter=',')
    nm = obs[:, 0]
    assert np.array_equal(nm, np.arange(360., 831.))
    bins = np.arange(360., 831., 10.)
    spd = np.interp(nm, bins, solar)
    # Transform the reference irradiance to the engine's working white.
    rgb = (obs[:, 1:] @ XYZ_TO_LINEAR.T) * spd[:, None]
    rgb[[0, -1], :] *= .5
    rgb *= EXTERNAL / np.sum(rgb, axis=0)
    return nm, rgb, bins, ozone


def coefficients(nm, bins, ozone, tau500, alpha, scale):
    ray = .00124062 * (nm / 1000.) ** (-4)
    aerosol = tau500 * (nm / 500.) ** (-alpha) / scale
    absorption = np.interp(nm, bins, ozone) * (300. * 2.687e20 / 15.)
    return np.stack((ray, aerosol, absorption), axis=0)


def column(altitude, scale):
    return np.stack((np.exp(-altitude/8.), np.exp(-altitude/scale),
                     np.maximum(0., 1.-np.abs(altitude-25.)/15.)), axis=-1)


def trace(distance, mu, h0, c, profile, coeff, n):
    """Gauss integration of both sightline and unobstructed upward Sun columns."""
    scale, ssa, g = profile[2:]
    t, w = np.polynomial.legendre.leggauss(n)
    t = .5 * (t + 1.)
    w *= .5
    r = RADIUS+h0

    def height(d):
        return np.sqrt(r*r+d*(d+2.*r*mu))-RADIUS

    d = distance*t
    h = height(d)
    assert np.all(h >= -1e-4) and np.all(h <= 10.)
    mu_sun = (r*SUN+d*c)/(RADIUS+h)
    assert np.all(mu_sun > .1)
    view = (d[:, None, None] * w[None, :, None] *
            column(height(d[:, None]*t[None, :]), scale)).sum(axis=1)
    # For an upward ray, the impact parameter b is constant and ds/dh = r/sqrt(r²-b²).
    b2 = (RADIUS+h)**2*(1.-mu_sun**2)
    a = h
    sun = np.zeros_like(view)
    for end in (10., 25., 40., 96.):
        dh = (end-a)[:, None]
        z = a[:, None]+dh*t
        jacobian = (RADIUS+z)/np.sqrt((RADIUS+z)**2-b2[:, None])
        sun += np.sum((dh*w*jacobian)[:, :, None]*column(z, scale), axis=1)
        a = np.full_like(h, end)
    light = np.exp(-(view+sun)@coeff)
    pr = 3.*(1.+c*c)/(16.*math.pi)
    pm = pr*2.*(1.-g*g)/(2.+g*g)/(1.+g*g-2.*g*c)**1.5
    density = column(h, scale)
    molecular = distance*pr*coeff[0]*((w*density[:, 0])@light)
    aerosol = distance*pm*ssa*coeff[1]*((w*density[:, 1])@light)
    return np.stack([molecular, aerosol, molecular+aerosol])


def main(file):
    s, _ = samples(file)
    nm, weights, bins, ozone = inputs()
    ranges = [(1, *AREAS[1]), (2, *AREAS[2]), (4, *AREAS[4]), (9, *AREAS[9]),
              (16, 'Water640', 'olden', 487, 636, 280, 8),
              (17, 'Field', 'olden', 323, 682, 55, 30),
              (18, 'Field', 'olden', 296, 624, 34, 15)]
    maxerr = 0.
    for title, profile in [('molecules', (0., 0., 1.2, .9, .8)),
                           ('shared', (.005328, 0., 1.2, .9, .8)),
                           ('coastal', (.05, 1.2, 2., .95, .6))]:
        three = coefficients(np.array([680., 550., 440.]), bins, ozone, *profile[:3])
        full = coefficients(nm, bins, ozone, *profile[:3])
        print(title, 'ID mean_km vis% / L_direct(R,M) ×1000 / 3-band / projected / projected code')
        for i, name, pose, x, y, w, h in ranges:
            take = ((s['x'] >= x) & (s['x'] < x+w) &
                    (s['y'] >= y) & (s['y'] < y+h))
            take &= s['material'] >= 2 if i in (4, 16) else s['material'] == 1
            distance, mu, h0 = s['path'][take].mean(axis=0)
            # Preserve mean axial displacement over a range of slant distances.
            mu = np.mean(s["path"][take, 0]*s["path"][take, 1]) / distance
            vis = s['sun'][take].mean()
            c = s['phase'][take].mean()
            args = (distance, mu, h0, c, profile)
            fast = trace(*args, three, 20)*EXTERNAL
            exact = trace(*args, full, 20)@weights
            finer = trace(*args, full, 40)@weights
            maxerr = max(maxerr, np.max(abs(exact-finer)))
            print(i, f'{distance:.4f} {vis*100:.3f}', '/',
                  vector(1000*exact[0], 4), vector(1000*exact[1], 4), '/',
                  vector(1000*fast[2], 4), '/', vector(1000*exact[2], 4), '/',
                  vector(legacy(exact[2])))
    print(f'Maximum 20→40 Gauss-node change {maxerr:.3g}')
    assert maxerr < 1e-10


if __name__ == '__main__':
    main(Path(sys.argv[1]) if len(sys.argv)>1 else ROOT / 'olden.bin')
