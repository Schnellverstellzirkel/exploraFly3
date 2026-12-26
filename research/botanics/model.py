"""Reproduce the radiometry constants and independent angular comparisons.

The renderer only needs shaders/botanics.glsl. NumPy and SciPy are offline.
"""
import numpy as np
from scipy.special import roots_legendre
from scipy.optimize import least_squares, linprog
from foliage import needles
from spectra import observations, weights, wl

diameter_tau = 1.65
clump_radius = diameter_tau * .5
hot = np.deg2rad(1.5)
spread = .27
gap_moment = .16608382046882916
gap_factors = np.array([.4250352, .4250352, .0368654])


def directions(sza, vza=0., raa=0.):
    s, v, a = np.deg2rad([sza, vza, raa])
    c = np.cos(s) * np.cos(v) + np.sin(s) * np.sin(v) * np.cos(a)
    return np.cos(s), np.cos(v), c


def quadrature(n):
    x, w = roots_legendre(n)
    return .5 * (x + 1), .5 * w


def scattering(c):
    theta = np.arccos(np.clip(c, -1, 1))
    ross = (np.sin(theta) + (np.pi / 2 - theta) * c) * (2 / (3 * np.pi))
    return np.stack((ross + c / 3, ross - c / 3), -1)


def reduce_phase():
    # Even approximation to the Ross factor. Enforce both endpoints to keep
    # the contribution from the unlit side at zero for collinear light.
    q = np.linspace(0, 1, 2001)
    target = np.sqrt(1 - q) + np.sqrt(q) * np.arcsin(np.sqrt(q)) - 1
    poly = np.column_stack((q, q*q, q*q*q))
    both = np.vstack((poly, -poly))
    sol = linprog([0, 0, 0, 1], np.c_[both, -np.ones(len(both))], np.r_[target, -target],
                  A_eq=[[1, 1, 1, 0]], b_eq=[np.pi / 2 - 1], bounds=(None, None))
    assert sol.success
    print('phase coefficients and max error', sol.x)
    # Numerical normalization over the sphere before attenuation.
    x, w = quadrature(96)
    assert np.max(abs(4 * w @ scattering(2*x - 1) - 1)) < 1.e-8


def stand(u, v, c):
    width2 = np.maximum(0, 2 - 2 * c)
    micro = 1 / (1 + np.sqrt(width2) / hot)
    macro = 1 / (1 + width2 / spread**2)
    scaled = lambda x: x + np.maximum(0, .5 - x)**2
    phase = scattering(c) * ((1 + micro) / (scaled(u) + scaled(v)))[..., None]
    shared = phase * macro[..., None]
    return np.concatenate([phase - shared, shared], axis=-1)


def sun_path(u, v, c, nodes=24, shortcut=None):
    """Beer attenuation to the entry point of a sphere of unit radius."""
    g = 1 / (1 + np.sqrt(np.maximum(0, 2 - 2 * c)) / hot)

    def escape(s):
        q = u - s * c
        t = np.sqrt(np.maximum(0, q * q + s * (2 * v - s))) - q
        return np.exp(-clump_radius * (t - np.minimum(s, t) * g))

    if shortcut is not None:
        a, b, d, e = shortcut
        w = .5 + v * (d + e * v * v)
        return w * escape(a * v) + (1 - w) * escape(b * v)
    total, hits = 0., 0.
    for z, weight in zip(*quadrature(nodes)):
        s = 2 * z * v
        w = weight * np.exp(-clump_radius * s)
        total += w * escape(s)
        hits += w
    return total / hits


def reduce_path():
    # Optical geometry only. Fit against 32,768 independent incoming and exit
    # directions and check the approximation on a fresh random sequence.
    for seed in [42, 43]:
        u, v, a = np.random.default_rng(seed).uniform(
            low=[-1, 0, 0], high=[1, 1, 2 * np.pi], size=(32768, 3)).T
        c = u * v + np.sqrt((1 - u * u) * (1 - v * v)) * np.cos(a)
        ref = sun_path(u, v, c, 64)
        if seed == 42:
            f = lambda x: sun_path(u, v, c, shortcut=x) - ref
            coeff = least_squares(f, [.423, 1.577, .238, -.018]).x
            print('reduced path', coeff)
        else:
            legendre = sun_path(u, v, c, 2)
            compact = sun_path(u, v, c, shortcut=coeff)
            for name, result in [('two-point Gauss', legendre), ('new two-point', compact)]:
                error = result - ref
                print(name, 'holdout RMS, max', (error @ error / len(error))**.5,
                      np.abs(error).max())
    return coeff


def sky_stand(v):
    u, w = quadrature(96)
    a = (np.arange(192) + .5) * (2 * np.pi / 192)
    c = u[:, None] * v + np.sqrt((1 - u[:, None]**2) * (1 - v**2)) * np.cos(a)
    return (2 * u * w) @ stand(u[:, None], v, c).mean(axis=1)


def sky_crown(v, z, n, joint=None, gradient=None):
    # v = n dot V, z = V.z, n = n.z. The clump integral uses the WORLD
    # upper hemisphere even for crowns on vertical and back-facing slopes.
    rings, rays, nodes = (18, 48, 12) if joint is None else (36, 72, 8)
    mu, w = quadrature(rings)
    a = (np.arange(rays) + .5) * 2 * np.pi / rays
    x = np.cos(a) * np.sqrt(1 - mu[:, None]**2)
    y = np.sin(a) * np.sqrt(1 - mu[:, None]**2)
    vh = np.sqrt(1 - z * z)
    nx = (v - z * n) / vh
    ny = np.sqrt(np.maximum(0., 1 - n * n - nx * nx))
    c = x * vh + z * mu[:, None]
    u = nx * x + ny * y + n * mu[:, None]
    attenuation = sun_path(u, v, c, nodes)
    phase = scattering(c) * attenuation[..., None]
    dome = 2 * w @ phase.mean(axis=1)
    if joint is None:
        return dome
    k = joint(np.sqrt(np.maximum(0., 2 - 2*c)))
    shared = 2 * w @ (phase * k[..., None]).mean(axis=1)
    if gradient is None:
        return np.stack((dome, shared))
    # The gradient follows the original normal, before reconstructing the
    # illuminated entry point of a possible exit-side hit.
    signed_v, original_z = gradient
    g = u + 2 * min(signed_v, 0.) * c + original_z * (mu[:, None]**3 - mu[:, None] - .25)
    return np.stack((dome, shared, 2 * w @ (phase * (g * (1-k))[..., None]).mean(axis=1)))


def reduce_stand(cover):
    # Project the four optical terms down to three. Matching c=-1 fixes b.
    # Matching c=1 constrains the sum of the two reflection coefficients.
    c = np.linspace(-1, 1, 10001)
    w = 1 / (1 + (2 - 2*c) / spread**2)
    u, v = scattering(c).T
    axis = (1-w)*u
    b = w[0]
    a = (axis @ ((w-b)*v)) / (axis @ axis)
    r, t, open_r, open_t = cover.transpose(1,0,2)
    r = r + a*(open_t - t)
    t = t + b*(open_t - t)
    material = np.stack([r, t, open_r - r])
    print('compressed stand R,T,delta R', material,
          'differences', material[:,1:] - material[:,:1], sep='\n')
    full = cover.transpose(1,0,2).reshape(4,-1)
    m = material.reshape(3,-1)
    ref = np.column_stack(((1-w)*u, (1-w)*v, w*u, w*v)) @ full
    error = np.column_stack((u, v, w*u)) @ m - ref
    print('stand projection', a, b, 'max', abs(error).max(),
          'fractional RMS', np.linalg.norm(error) / np.linalg.norm(ref))
    assert abs(error).max() < .0001

    # Fit the integrated response directly for every material channel using
    # the same three vectors. Match value and slope at the oblique split.
    v = np.linspace(0, 1, 129)
    stand_ref = np.array([sky_stand(t) for t in v]) @ full
    g = np.maximum(0., .5 - v)
    cubic = np.column_stack((np.ones(len(v)), v, v*v, v**3, g*g, g**3))
    h = np.concatenate([(basis[:,None,:] * m[i,None,:,None]).reshape(-1, basis.shape[1])
                        for i, basis in enumerate([cubic,cubic,cubic[:,[0,1,4]]])], axis=1)
    d = np.linalg.lstsq(h, stand_ref.ravel(), rcond=None)[0]
    print('stand sky max', abs(h @ d - stand_ref.ravel()).max())
    print(d[:12].reshape(2, 6).T, d[12:])


def reduce_clump_sky():
    x = np.arange(1536) + .5
    z = 2 * x / len(x) - 1
    a = 2 * np.pi * np.mod(x * .754877666, 1.)
    v = np.mod(x * .569840296, 1.)
    n = v * z + np.sqrt((1 - v * v) * (1 - z * z)) * np.cos(a)
    ref = np.array([sky_crown(*entry) for entry in zip(v, z, n)])
    basis = np.stack([np.ones(len(v)), v, v*v, n, v*n, v*v*n, z, v*z, v*v*z], axis=1)
    d = np.linalg.lstsq(basis, ref, rcond=None)[0]
    print('sky clump', 'rms', np.std(basis @ d - ref, axis=0), d, sep='\n')


def full_crown(c, shortcut):
    """Conditional radiance integrated over the projected disk, per hit."""
    v, w = quadrature(32)
    a = np.cos((.5 + np.arange(80)) * (2 * np.pi / 80))
    projection = w * v * (1 - np.exp(-diameter_tau * v))
    v = v[:, None, None]
    u = v * c + np.sqrt((1 - v * v) * (1 - c * c)) * a[None, :, None]
    path = sun_path(u, v, c, shortcut=shortcut)
    transmission = (projection @ path.mean(axis=1)) / projection.sum()
    return transmission[:,None] * scattering(c)


def crown_ratio(optics, shortcut):
    # Forsström et al. 2021 Fig 6, 40° light, nonprincipal noncross azimuths.
    c = np.array([directions(40, theta, phi)[2] for phi in [15, 45, 75, 105, 135, 165]
                  for theta in [21.2, 48.6, 76.2]])
    dsc = full_crown(c, shortcut) @ optics
    return dsc[:9].sum(axis=0) / dsc[9:].sum(axis=0)


def energy(clump, cover, shortcut):
    t = diameter_tau
    hit = 1 - 2*(1 - (1+t)*np.exp(-t)) / (t*t)
    print('hit and STAR', hit, 3*hit/(8*t))
    # Sphere has no preferred orientation. Integrate the escaping light over
    # all solid angles normalized by intercepted power. The rest is absorbed.
    u, w = quadrature(80)
    scatter = 4*w @ full_crown(2*u - 1, shortcut) @ clump
    assert np.all((scatter > 0) & (scatter < clump.sum(axis=1)))
    print('clump escaping per intercepted photon', scatter)
    # Reciprocity gives the directional albedo for each input direction.
    dhr = np.array([sky_stand(z) @ cover for z in np.linspace(0, 1, 129)])
    print('stand DHR range', dhr.min(), dhr.max())
    assert dhr.min() > 0 and dhr.max() < 1


def extinction(s):
    # Treat a conifer shoot as the scattering unit. Approximate recollision
    # as 1 minus shoot clumping. No shoot correction for broadleaf.
    r, t = s.transpose((1, 0, 2))
    escape = np.array([.64, .59, 1.])[:, None]
    ratio = escape / (1 - (1 - escape) * (r + t))
    return .5 - .25 * ratio * (r + t), ratio * (r - t) / 6


def projected(z, k):
    # Angular gap factors from hemispherical photography. See ground.py.
    return 1 + k*(gap_moment - z**8)


def reduce_shade(s):
    a, b = extinction(s)
    print('shade optical depths per unit effective LAI', a, b, sep='\n')
    print('shade species differences', a[1:] - a[0], b[1:] - b[0], sep='\n')
    # Fit a positive quadrature for sky light. Include the full range of
    # optical depths and angular factors. No stand observations enter here.
    m, p = quadrature(128)
    rng = np.random.default_rng(515)

    def samples(count):
        x, k, ratio = rng.uniform(low=[0, 0, .002], high=[4, .45, .030],
                                  size=(count, 3)).T

        def q(z):
            return np.exp(-x[:,None]*(1/z + ratio[:,None])*projected(z, k[:,None]))

        def compact(f):
            order = (len(f) + 1) // 2
            return q(f[:order]) @ np.r_[f[order:], 1 - f[order:].sum()]

        return q(m) @ (2*m*p), compact

    truth, compact = samples(2048)
    ref, check = samples(16384)
    for order in [2,3,4]:
        init, w = quadrature(order)
        fit = least_squares(lambda f: compact(f) - truth,
                            np.r_[init, (2*init*w)[:-1]], bounds=(0, 1))
        delta = check(fit.x) - ref
        print('shade sky', order, 'nodes', 'rms', np.mean(delta**2)**.5,
              'max', abs(delta).max(), 'max fractional', abs(delta/ref).max())
        if order == 4:
            z = fit.x[:order]
            print('reciprocal cosines', 1/z, 'basis', gap_moment - z**8,
                  'weights', np.r_[fit.x[order:], 1 - fit.x[order:].sum()])
    for angle in [0, 40, 60, 80]:
        h = np.array([3.76, 1.75, 2.94])[:, None]
        z = np.cos(np.deg2rad(angle))
        print('shade', angle, 'direct', np.exp(-h*(a/z + b)*projected(z, gap_factors[:,None])))


def foliage_spectra(obs):
    r, t = needles()
    r = np.vstack((r, obs['birch'][:2].mean(axis=0)))
    t = np.vstack((t, obs['birch'][2]))
    # Unresolved twig fractions, centres of intervals in Kuusinen et al. 2021.
    wood = np.array([.093, .163, .156])[:, None]
    r = r * (1 - wood) + obs['bark'][:, 1] * wood
    t = t * (1 - wood)
    return r, t


def calibration(shortcut):
    obs = observations()
    r, t = foliage_spectra(obs)
    vis = (wl >= 400) & (wl <= 700)
    for path in [None, shortcut]:
        rt = np.stack([r[:, vis].mean(axis=1), t[:, vis].mean(axis=1)])
        print('VIS crown backward/forward', crown_ratio(rt, path))

    s = np.stack((r @ weights.T, t @ weights.T), axis=1)
    print('clump (reflection, transmission)\n', s)
    reduce_shade(s)

    def observation(angles, diffuse, spectra):
        u, v, c = directions(*angles)
        return (1 - diffuse) * (stand(u, v, c) @ spectra) + diffuse * (sky_stand(v) @ spectra)

    d = obs['diffuse'] @ weights.T
    nadir = obs['nadir'] @ weights.T
    def at_nadir(material):
        return np.mean([observation(a, b, material)
                        for a, b in zip([(44.3,), (42.35,)], d[1:])], axis=0)

    cold = np.concatenate((s, np.zeros_like(s)), axis=1)
    hot = np.concatenate((np.zeros_like(s), s), axis=1)
    norm = (nadir.mean(axis=1) - at_nadir(hot)) / at_nadir(cold)
    calibrated = cold * norm[:, None, :] + hot
    print('stand (reflection, transmission)\n', calibrated)
    energy(s, calibrated, shortcut)
    reduce_stand(calibrated)
    # Never fit the three CHRIS directional observations. Their angles are
    # all on the backscatter side, including one near nadir.
    pred = np.array([observation((36.6, v, a), d[0], calibrated)
                     for v, a in [(7.62, -22.46), (37.23, 19.79), (56.71, 23.43)]])
    measured = (obs['directional'] @ weights.T).transpose((1, 0, 2))
    print('CHRIS D65 prediction, observation\n', pred, '\n', measured)
    delta = measured - pred
    print('CHRIS residual across species, mean and population SD per angle',
          delta.mean(axis=1), delta.std(axis=1), sep='\n')
    y = [.2126, .7152, .0722]
    for name, values in [('model', pred), ('CHRIS', measured)]:
        print(name, 'luminance ratio\n', values @ y / (values[0] @ y))
    for label, estimate in [('canopy', pred), ('nadir', nadir.mean(axis=1)),
                            ('Lambert', np.array([.032, .067, .027]))]:
        e = estimate - measured
        print(label, 'CHRIS RMSE linear RGB', np.sqrt(np.mean(e**2)), 'Y', np.sqrt(np.mean((e @ y)**2)))


if __name__ == '__main__':
    np.set_printoptions(precision=7, suppress=True)
    reduce_phase()
    calibration(reduce_path())
    reduce_clump_sky()
