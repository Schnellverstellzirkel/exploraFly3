#!/usr/bin/env python3
"""Compare GGX lobe approximations with phase integration of corrugated roofs."""
import numpy as np

MATERIALS = (
    ('sheet', .42, .23),
    ('clay', .625, .26),
    ('slate', .625, .045),
)


def normalize(v):
    return v / np.maximum(1e-12, np.linalg.norm(v, axis=1, keepdims=True))


def directions(rng, n):
    # Uniform solid angle over each hemisphere, excluding the grazing
    # tail where the microscopic height field also requires self-occlusion.
    p = rng.random(n) * (2*np.pi)
    z = rng.uniform(.26, 1., n)
    xy = np.sqrt(1-z*z)
    return np.column_stack((xy*np.cos(p), xy*np.sin(p), z))


def sample(seed, count):
    rng = np.random.default_rng(seed)
    view = directions(rng, count)
    light = directions(rng, count)
    half = normalize(view + light)
    fresnel = .04 + .96*(1-np.sum(view*half, axis=1))**5
    return (view.T, light.T, half.T, fresnel)


def lobe(params, rough, along, across):
    view, light, half, fresnel = params
    nv, nl, nh = view[2], light[2], half[2]
    base = rough**4
    a, b = base+along, base+across
    d = 1/(np.pi*np.sqrt(a*b)*(half[0]**2/a + half[1]**2/b + nh*nh)**2)
    v = np.sqrt(a*view[0]**2+b*view[1]**2+nv*nv)
    l = np.sqrt(a*light[0]**2+b*light[1]**2+nl*nl)
    return fresnel*d*.5*nl/(v*nl+l*nv)


def reference(params, rough, slope, n=96):
    view, light, half, fresnel = params
    total = np.zeros_like(fresnel)
    a = rough**4
    for i in range(n):
        k = slope*np.sin((i+.5)*(2*np.pi/n))
        length = np.hypot(1., k)
        nv, nl, nh = [(ray[0]*k+ray[2])/length for ray in (view, light, half)]
        d = a/(np.pi*(1+(a-1)*nh**2)**2)
        vis = .5/(nl*np.sqrt(a+(1-a)*nv*nv) + nv*np.sqrt(a+(1-a)*nl*nl))
        # A crest occupies more or less of the projected area as it turns away.
        projected = nv*length/view[2]
        total += fresnel*d*vis*nl*projected
    return total/n


def errors(params, truth, rough, slope, factor, axis=True):
    variance = .5*slope*slope*factor
    a, b = (variance, 0.) if axis else (.5*variance, .5*variance)
    estimated = lobe(params, rough, a, b)
    diff = estimated-truth
    return np.sqrt(np.mean(diff*diff)/np.mean(truth*truth)), diff.mean()/truth.mean()


def split(params, rough, slope, factor):
    def rotate(d, k):
        length = np.hypot(1., k)
        return np.array([(d[0]-k*d[2])/length, d[1], (d[2]+k*d[0])/length])
    view, light, half, fresnel = params
    result = np.zeros_like(fresnel)
    for sign in (-1, 1):
        m = sign*(2/np.pi)*slope
        variance = (.5*slope*slope - m*m)*factor
        band = (rotate(view, m), rotate(light, m), rotate(half, m), fresnel)
        result += .5*(1+view[0]*m/view[2])*lobe(band, rough, variance, 0.)
    return result


def wall_bounce():
    # Integrate the lower hemisphere at a vertical Lambertian receiver.
    # A ray in azimuth phi reaches sunny ground beyond the strip only
    # for polar angles exceeding atan(width / (height*cos(phi))).
    p, w = np.polynomial.legendre.leggauss(128)
    c = np.cos(p*np.pi/2)
    ratio = np.r_[0., np.geomspace(.001, 1000., 2048)]
    t = np.arctan(ratio[:, None] / c[None, :])
    solid = (np.pi/4 - .5*t + .25*np.sin(2*t)) @ (w*c)
    error = np.max(np.abs(solid-1/np.hypot(1., ratio)))
    print('Wall ground bounce fraction max abs error %.7g' % error)


def main():
    wall_bounce()
    train = sample(911, 4096)
    test = sample(179, 32768)
    z = np.linspace(0., 1., 10001)
    q = z*z
    gain = (1.-q)*(1.-.644934*q+.144934*q*q)
    print('Box transfer max abs error %.6g over [0,1]' % np.abs(gain-np.sinc(z)).max())
    for name, rough, slope in MATERIALS:
        ref = reference(train, rough, slope)
        def tune(axis):
            return min(np.arange(0., 12.01, .05),
                       key=lambda k: errors(train, ref, rough, slope, k, axis)[0])
        directional, circular = tune(True), tune(False)
        fit = min(np.arange(0., 4.01, .05),
                  key=lambda k: np.mean((split(train, rough, slope, k)-ref)**2))
        truth = reference(test, rough, slope)
        print(name)
        for tag, factor, axis in (('flat', 0., True), ('isotropic', circular, False),
                                  ('ridge-aligned', directional, True)):
            error, bias = errors(test, truth, rough, slope, factor, axis)
            print('  %-15s scale %.2f   relative RMS %.5f   energy bias %+.5f' %
                  (tag, factor, error, bias))

        for tag, factor in [('split fit', fit), ('split shader', 2.45 if name == 'sheet' else 1.9)]:
            if tag == 'split shader' and name == 'slate':
                continue
            diff = split(test, rough, slope, factor)-truth
            error = np.sqrt(np.mean(diff*diff)/np.mean(truth*truth))
            print('  %-15s scale %.2f   relative RMS %.5f   energy bias %+.5f' %
                  (tag, factor, error, diff.mean()/truth.mean()))


if __name__ == '__main__':
    main()
