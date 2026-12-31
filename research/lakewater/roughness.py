"""Numerical check of facetFresnel in shaders/water.glsl using visible slopes."""
import numpy as np
from numpy.polynomial import legendre, hermite


def fresnel(cosine):
    c = np.clip(cosine, 0., 1.)
    u = c / np.sqrt(7/9 + c*c)
    p = (1-u) / (1+u)
    q = (9-16*u) / (9+16*u)
    return (p*p + q*q) * .5


def integrate(c, s, t):
    # With c the view cosine, A = c + sqrt(1-c²) x is the projected
    # area per unit horizontal area for longitudinal slope x.
    # Integrate only A > 0. The transverse slope y affects the incidence
    # cosine through length(normal), with no effect on projected area.
    q, w = legendre.leggauss(56)
    b, a = hermite.hermgauss(10)
    r = np.sqrt(1.-c*c)
    lower = np.maximum(-8., -c/np.maximum(1e-12, r*s))
    z = lower + (8.-lower) * (.5+.5*q[:, None])
    x, y = z*s, np.sqrt(2.)*b*t
    area = c+r*x
    weights = area*np.exp(-.5*z*z)*w[:, None]
    value = fresnel(area/np.sqrt(1.+x*x+y*y))
    return (value*weights*a).sum(axis=(-2, -1))/(weights.sum(axis=(-2, -1))*a.sum())


def fit(c, s, t):
    k = 1.30 + c/np.maximum(.00001, c+.536*s) + 11.44*s
    mean = np.sqrt(c*c+s*s*k) - 4.54*s*s
    return fresnel(mean*(1.+.5*(s*s-t*t)))


def check():
    c = np.linspace(0., 1., 121)[:, None, None, None]
    assert np.max(abs(fit(c, 0., 0.)-fresnel(c))) < 1e-12
    errors = []
    for ratio in (.4, .5, .6, 1., 1.66, 2., 2.4):
        s = np.linspace(.001, .25, 40)[None, :, None, None]/max(1., ratio)
        t = s*ratio
        target = integrate(c, s, t)
        old = fresnel(np.sqrt(c*c+.85*(s*s+t*t)))
        errors.append(np.stack((old, fit(c, s, t)))[..., 0, 0]-target)
    for name, error in zip(('Total variance', 'Projected fit'), np.stack(errors, axis=1)):
        rms, peak = np.sqrt(np.mean(error**2)), np.max(np.abs(error))
        print(f'{name:16} RMS {rms:.6f}  peak {peak:.6f}')
    assert rms < .002 and peak < .012


if __name__ == '__main__':
    check()
