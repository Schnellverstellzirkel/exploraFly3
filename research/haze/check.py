"""Numerical checks for the packed volume. No game files or GPU required."""
import numpy as np

R = 6371.
SAMPLES = 32768
RAY = np.array([.005802, .013558, .033100])
OZONE = np.array([.000650, .001881, .000085])
BETA_M = .00444
rng = np.random.default_rng(41328)


def density(z):
    return np.maximum(0., 1.-np.abs(z-25.)/15.)


def primitive(z):
    a = np.clip(z-10., 0., 15.)
    b = np.clip(z-25., 0., 15.)
    return a*a/30. + b*(1.-b/30.)


def height(eye, mu, d):
    r = R+eye
    q = d*(d+2*r*mu)
    return eye + q / (r+np.sqrt(r*r+q))


def exact(eye, mu, d):
    # Independent double-precision reference including all three species.
    x, w = np.polynomial.legendre.leggauss(80)
    molecular = np.zeros_like(eye)
    aerosol = np.zeros_like(eye)
    ozone = np.zeros_like(eye)
    for t, weight in zip(.5*(1+x), .5*w):
        h = height(eye, mu, t*d)
        molecular += weight*np.exp(-h/8)
        aerosol += weight*np.exp(-h/1.2)
        ozone += weight*density(h)
    return molecular*d, aerosol*d, ozone*d


def packed(eye, mu, d):
    # Centre of the 96×54 footprint. Isolate distance interpolation,
    # RGBA16f quantization, and analytic molecular and ozone reconstruction.
    eye, mu, d = (a.astype('f') for a in (eye, mu, d))
    p = 47*np.sqrt(d/64.)
    j = np.floor(p)
    fraction = (p-j)*(p+j)/(2*j+1)
    reconstructed = 64*(j**2+(2*j+1)*fraction)/(47*47)
    assert np.abs(reconstructed-d).max() < 3e-5
    aerosol = np.zeros_like(eye)
    total = np.zeros_like(eye)
    for i in range(1, 48):
        start, end = 64*((i-1)/47)**2, 64*(i/47)**2
        half = .5*(start+end)
        y = half**2*(1.-mu*mu)
        h = eye + mu*half + y/(R+np.sqrt(R*R-y))
        total += (end-start)*np.exp(-np.maximum(h, 0.)/1.2)
        a = total.astype('f2').astype('f')
        aerosol += a*np.where(j == i, 1.-fraction, np.where(j+1 == i, fraction, 0.))
        # Every needed nearer x/y texel has an upperZ >= this ray.z.
        unsafe = (start > .4) & (eye + start*(mu+start*(.5/R)) < -.002)
        assert not np.any(unsafe & (i <= np.ceil(p)))
    rise = d*mu
    curvature = (.5/R)*(d*d-rise*rise)
    dz = np.abs(rise+curvature)
    mean = eye+.5*rise+curvature/3.
    x2 = dz*dz/256.
    molecular = d*np.exp(-mean/8)*(1.+x2*(1./6+x2/120))
    lo, hi = mean-.5*dz, mean+.5*dz
    ozone = np.where(dz > .02, (primitive(hi)-primitive(lo))/np.maximum(.02, dz), density(mean))
    molecular = np.where(dz > 10., 8*d*(np.exp(-lo/8)-np.exp(-hi/8))/np.maximum(10., dz), molecular)
    return molecular, aerosol, ozone*d


def transmission(mol, mie, ozone):
    return np.exp(-mol[:, None]*RAY - BETA_M*mie[:, None] - ozone[:, None]*OZONE)


def trial(kind):
    n = SAMPLES
    if kind == 'near':
        eye = rng.uniform(.002, 2., n)
        d = np.exp(rng.uniform(np.log(.0005), np.log(.6), n))
        mu = rng.uniform(-1., 1., n)
    elif kind == 'horizon':
        eye = rng.uniform(.00001, .5, n)
        d = rng.uniform(.2, 64, n)
        tangent = -np.sqrt(eye*(2*R+eye))/(R+eye)
        mu = tangent + rng.uniform(-.002, .015, n)
    else:
        eye = rng.uniform(10., 25., n) if kind == 'upper' else rng.uniform(.00001, 10., n)
        target = rng.uniform(0., 28. if kind == 'upper' else 5., n)
        d = rng.uniform(np.abs(target-eye), 64., n)
        mu = ((target-eye)*(2*R+target+eye)-d*d)/(2*d*(R+eye))
    t = np.clip(-mu*(R+eye), 0., d)
    valid = height(eye, mu, t) >= 0.
    eye, mu, d = eye[valid], mu[valid], d[valid]
    a, b, c = exact(eye, mu, d)
    x, y, z = packed(eye, mu, d)
    truth = transmission(a, b, c)
    print(kind, len(eye), 'rms, p99, max |ΔT| in percentage points')
    for label, model, limit in [('molecular + ozone', (x, b, z), .1),
                                ('full, centred ray', (x, y, z), .3)]:
        error = 100.*np.abs(truth-transmission(*model))
        print(f'{label:20s} {np.sqrt(np.mean(error**2)):.6f}',
              f'{np.percentile(error,99):.6f} {error.max():.6f}')
        assert error.max() < limit, kind


def footprint():
    # Project onto a random camera's vertical axis in local lens coordinates.
    n = 6*SAMPLES
    span = rng.uniform(.01, 2.5, (n, 2))
    centre = rng.uniform(-1., 1., (n, 2))*span
    half = 2.*span/[96., 54.]
    query = centre + rng.uniform(-1., 1., (n, 2))*half
    up = rng.normal(size=(n, 3))
    up /= np.linalg.norm(up, axis=1, keepdims=True)

    def z(v):
        ray = np.column_stack((v, np.ones(n)))
        return (ray*up).sum(axis=1)/np.linalg.norm(ray, axis=1)
    ratio = (z(query)-z(centre))/np.linalg.norm(half, axis=1)
    assert np.max(ratio) <= 1.
    print('camera footprints', n, 'maximum observed Δz / bound', np.max(ratio))


if __name__ == '__main__':
    footprint()
    for test in ('near', 'horizon', 'terrain', 'upper'):
        trial(test)
