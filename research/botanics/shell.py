"""Reduce explicit branch lighting to a single ellipsoidal crown response.

The input comes from tests/botanicslod.cpp. No photographs, terrain colours,
identified locations, display transform or game cameras enter this fit.
"""
from pathlib import Path

import numpy as np

from model import (foliage_spectra, hot, observations, quadrature, scattering,
                   sun_path, weights)

root = Path('.cache/botanics/shell')
species_terms = [0, 1, 8]


def dot(a, b):
    return (a*b).sum(axis=-1)


def unit(x):
    return x / np.linalg.norm(x, axis=-1, keepdims=True)


def moments(c, h, z, q, g):
    # H is the shared narrow backscatter peak. The remaining moments all
    # vanish at exact alignment. The result is affine in the shell point.
    H = hot / (hot + np.sqrt(np.maximum(0., 2 - 2*c)))
    f = 1 - H
    return np.stack((H, f, c*f, g*f, h**3*f, q*h**3*f, z*z*f, q*z*f,
                     q*f, z*f, g*c*f), axis=-1)


def dome_derivatives(z):
    # By azimuthal symmetry the unclipped integral is affine in q.z and
    # q.xy dot V.xy. Evaluate the intercept and both gradients.
    z = np.clip(z, -.999999, .999999)
    h, w = quadrature(36)
    h = h[:, None]
    phi = (np.arange(72) + .5) * 2*np.pi / 72
    x = np.cos(phi) * np.sqrt(1-h*h)
    a = np.sqrt(1-z*z)
    c = x*a + z*h
    response = scattering(c) * (2*w[:, None, None] / len(phi))

    def integral(q, u):
        m = moments(c, h, z, q, u*(x/a-1))
        return response.reshape(-1, 2).T @ m.reshape(-1, m.shape[-1])

    offset = integral(0., 0.)
    return np.stack((offset, integral(1., 0.)-offset, integral(0., 1.)-offset))


class Patches:
    def __init__(self, name):
        rows = np.loadtxt(root / f'{name}.csv', delimiter=',', skiprows=1)
        if not np.isfinite(rows).all():
            raise ValueError(f'Invalid observations in {name}')
        # Last bin counts geometry outside the ellipsoid. It has no matching q.
        interior = rows[rows[:, 9] < 100]
        sza, vza, raa, _, sp, r, a, x, y, idx, count, beam, sky = interior.T
        self.label = name
        self.species = sp.astype(int)
        self.count, self.beam, self.sky = count, beam, sky
        self.group = np.cumsum(np.r_[0, np.diff(idx) <= 0])
        self.weights = np.bincount(self.group, weights=count)
        if len(self.weights) != (522 if name == 'train' else 594):
            raise ValueError(f'Incomplete angle sweep in {name}')
        # Projected disk coordinates in the tangent frame of the unit sphere.
        sun, eye, azimuth = np.deg2rad([sza, vza, raa])
        self.l = np.stack((np.sin(sun)*np.cos(azimuth), np.sin(sun)*np.sin(azimuth),
                           np.cos(sun)), axis=1)
        self.v = np.stack((np.sin(eye), np.zeros_like(eye), np.cos(eye)), axis=1)
        self.scale = np.stack((np.ones_like(a), np.ones_like(a), r/a), axis=1)
        axis = unit(self.v*self.scale)
        tangent = np.stack((-y*axis[:, 2], x, y*axis[:, 0]), axis=1)
        self.q = tangent + axis*np.sqrt(1-x*x-y*y)[:, None]
        # Uniform projected area on the disk has mean axial coordinate 2/3.
        self.mean = (2/3)*axis
        self.c = dot(self.v, self.l)
        self.z = self.v[:, 2]

    def average(self, values):
        return np.bincount(self.group, weights=self.count*values) / self.weights

    def design(self, colours, point):
        q = point[:, 2]
        g = dot(point[:, :2], self.l[:, :2] - self.v[:, :2])
        direct = moments(self.c, self.l[:, 2], self.z, q, g)
        material = colours[self.species]
        direct *= dot(scattering(self.c), material)[:, None]
        dome = np.zeros_like(direct)
        position = np.stack((np.ones_like(q), q, dot(point[:, :2], self.v[:, :2])), axis=1)
        for z in np.unique(self.z):
            sky = dome_derivatives(z)
            for s in range(3):
                use = (self.z == z) & (self.species == s)
                dome[use] = position[use] @ np.einsum('ijk,j->ik', sky, colours[s])

        def expand(f):
            return np.column_stack((f, *(f[:, species_terms]*(self.species == s)[:, None]
                                         for s in (1, 2))))
        return expand(direct), expand(dome)

    def estimate(self, colours):
        # Balance radiance scales, then give the area-integrated tree twice
        # the residual weight of local patches to favour level continuity.
        weight = np.sqrt(self.count)[:, None]
        whole = 2*np.sqrt(self.weights.mean())
        direct, sky = self.design(colours, self.q)
        dm, sm = self.design(colours, self.mean)
        cuts = np.column_stack((direct, self.beam))
        diffuse = np.column_stack((sky, self.sky))
        averaged = lambda x: np.stack([self.average(v) for v in x.T], axis=1)
        both = np.vstack((cuts*weight, .8*diffuse*weight,
                          averaged(np.column_stack((dm, self.beam)))*whole,
                          averaged(np.column_stack((sm, self.sky)))*(.8*whole)))
        coeff = np.linalg.lstsq(both[:, :-1], both[:, -1], rcond=None)[0]
        per_species = np.tile(coeff[:11], (3, 1))
        per_species[1:, species_terms] += coeff[11:].reshape(2, 3)
        return per_species

    def evaluate(self, colours, coef, dome):
        z, q = self.z, self.q[:, 2]
        tint = colours[self.species]
        phase = dot(scattering(self.c), tint)
        n = unit(self.q*self.scale)
        u, v = dot(n, self.l), dot(n, self.v)
        tr = sun_path(u, v, self.c, shortcut=[.32505939, 1.54931276, .10238802, .07554253])
        top = .5 + .5*q
        r = (.3809073 + v*(-.0827185 - .0120277*v)
             + n[:, 2]*(.1152374+v*(-.0196767-.0066191*v))
             + z*(.2676968+v*(-.1886756+.034759*v)))
        t = (.3817809 + v*(-.0951906 - .0538225*v)
             + n[:, 2]*(.1124478+v*(.0035327-.021407*v))
             + z*(-.2676904+v*(-.0371617+.0735628*v)))
        old_beam = phase*top*tr
        old_sky = dot(np.stack((r, t), axis=1), tint)*(.26+.74*top)

        def compare(label, value, target):
            e = value-target
            rel = np.sqrt((self.count @ e**2)/(self.count @ target**2))
            avg = np.linalg.norm(self.average(e))/np.linalg.norm(self.average(target))
            print('%-14s patch %.6f whole %.6f' % (label, rel, avg))

        print(self.label, 'groups', len(self.weights), 'patches', len(self.q))
        compare('height beam', old_beam, self.beam)
        compare('height sky', old_sky, self.sky)
        g = dot(self.q[:, :2], self.l[:, :2]-self.v[:, :2])
        f = moments(self.c, self.l[:, 2], z, q, g)
        a = coef[self.species]
        beam = phase*np.clip(dot(f, a), 0., 1.)
        base = a[:, 1]+a[:, 8]*q
        b = sky_basis(z, q, dot(self.q[:, :2], self.v[:, :2]), base)
        compare('shell beam', beam, self.beam)
        compare('shell sky', dot(b @ dome, tint), self.sky)


def sky_basis(z, q, u, base):
    return np.stack((np.ones_like(z), z, z*z, q, z*q, u, z*u, z**3, z*z*q,
                     base, base*z), axis=-1)


def project_sky(coef, count, rings, rays, offset):
    # Different shell proportions and viewing angles. The clipped beam is
    # integrated here, independently of the linear system used for the fit.
    i = np.arange(count)+.5
    z = 2*i/count-1
    t = np.mod(i*.569840296, 1.)
    a = np.mod(i*.754877666, 1.)*2*np.pi
    ratio = .32+.68*np.mod(i*.438579021, 1.)
    ct = z*ratio/np.sqrt(1-z*z+(z*ratio)**2)
    st = np.sqrt(1-ct*ct)
    r = np.sqrt(1-t*t)
    q = ct*t + st*np.cos(a)*r
    u = st*t - ct*np.cos(a)*r
    v = np.sin(a)*r
    mu, w = quadrature(rings)
    phi = (np.arange(rays)+offset)*2*np.pi/rays
    x = (np.sqrt(1-mu[:, None]**2)*np.cos(phi)).ravel()
    y = (np.sqrt(1-mu[:, None]**2)*np.sin(phi)).ravel()
    h, weight = np.repeat(mu, rays), np.repeat(2*w/rays, rays)

    def integrate(z, q, u, v):
        horizontal = np.sqrt(1-z*z)
        c = x*horizontal + h*z
        g = u*(x-horizontal) + v*y
        tr = moments(c, h, z, q, g) @ coef.T
        return (weight*np.clip(tr.T, 0., 1.)) @ scattering(c)

    target = np.stack([integrate(*s) for s in zip(z, q, u, v)])
    base = coef[:, 1]+coef[:, 8]*q[:, None]
    ze, qe, ue = np.broadcast_arrays(z[:, None], q[:, None], u[:, None]+np.zeros_like(base))
    basis = sky_basis(ze, qe, ue*np.sqrt(1-ze*ze), base)
    return basis, target


if __name__ == '__main__':
    np.set_printoptions(precision=8, suppress=True)
    r, t = foliage_spectra(observations())
    optics = np.stack((r @ weights.T, t @ weights.T), axis=1)
    luminance = optics @ np.array([.2126, .7152, .0722])
    train = Patches('train')
    coefficients = train.estimate(luminance)
    print('beam coefficients', coefficients, sep='\n')
    b, target = project_sky(coefficients, 1024, 30, 64, .5)
    sky = np.linalg.lstsq(b.reshape(-1, 11), target.reshape(-1, 2), rcond=None)[0]
    print('sky coefficients', sky, sep='\n')
    b, target = project_sky(coefficients, 777, 36, 72, .25)
    observed = np.einsum('ijk,jkl->ijl', target, optics)
    err = np.einsum('ijk,jkl->ijl', b@sky, optics)-observed
    print('sky relative RMS', np.linalg.norm(err)/np.linalg.norm(observed),
          'max', abs(err).max(), 'minimum', (observed+err).min())
    train.evaluate(luminance, coefficients, sky)
    for name in ('check', 'short', 'fine'):
        Patches(name).evaluate(luminance, coefficients, sky)
