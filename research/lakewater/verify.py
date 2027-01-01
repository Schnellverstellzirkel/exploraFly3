"""Numerically audit the real-time water response against 1 nm integration.

Use a file exported by build/wateroptics. The reference uses the exact
per-wavelength path terms for two oblique rays, variable bottom albedo,
and continuous material parameters. Light is integrated from blackbody
spectra and a blue sky spectrum to test the RGB lighting basis as well.
"""
import sys
import numpy as np
from reflectance import color_response, nm

response = color_response(6500)
aw = np.interp(nm, np.arange(380., 761., 10.), [
    .0100, .0088, .00663, .00473, .00454, .00495, .00635, .00922, .00979, .0106,
    .0127, .0150, .0204, .0325, .0409, .0434, .0474, .0565, .0619, .0695,
    .0896, .1351, .2224, .2644, .2755, .2916, .3108, .3400, .4100, .4390,
    .4650, .5160, .6240, .8270, 1.231, 1.6211, 2.5319, 2.7334, 2.771,
])
profiles = np.asarray([
    (.16, 8., .003, .084, .026, .0203),
    (.06, 3., .016, .16, .026, .0203),
    (.12, 1.2, .18, 5., .026, .0203),
    (3., 90., .14, .55, .18, .012)
])
names = ['mineral', 'marine', 'humic', 'clay']


def exact(medium, load, depth, sec_s, sec_v, bed):
    """Spectral transfer, divided by downwelling and surface exit transmissions."""
    m0, m1, g0, g1, particle_a, particle_bb = profiles[medium]
    mass = m0 * (m1/m0)**load
    cdom = g0 * (g1/g0)**load
    a = aw + cdom * np.exp(.017*(440 - nm))
    a += mass * particle_a * (.23 + .77*np.exp(.015*(440 - nm)))
    bb = .0007*(550/nm)**4.32 + mass * particle_bb * (550/nm)**.811
    k = a + bb
    u = bb/k
    column = 1.03*np.sqrt(1 + 2.4*u)
    bottom = 1.04*np.sqrt(1 + 5.4*u)
    r = (.089*u + .125*u**2) * (1 - np.exp(-k * depth * (sec_s + column*sec_v)))
    r += bed/np.pi * np.exp(-k * depth * (sec_s + bottom*sec_v))
    return np.pi * 9/16 * r / (1 - 1.7*r)


def filtered(table, medium, load, depth, sec_s, sec_v, bed):
    """Shader computation with bilinear interpolation over the FP16 table."""
    h = depth * (sec_s + 1.4*sec_v)/2.4
    x = np.minimum(np.log2(1 + 16*h)/12, 1.) * 63
    y = load * 7
    i = np.minimum(x, 62).astype(int)
    j = np.minimum(y, 6).astype(int)
    tx, ty = x-i, y-j
    j += medium*8
    i, j = i[:, 0], j[:, 0]
    a = table[:, j, i] * (1-tx) + table[:, j, i+1] * tx
    b = table[:, j+1, i] * (1-tx) + table[:, j+1, i+1] * tx
    white, red, blue = a*(1-ty)+b*ty
    derivative = np.stack((white[..., 3], red[..., 3], blue[..., 3]), axis=-1)
    d = derivative * (bed-.12)
    d *= 1 + d * (1.7 * 16/(9*np.pi)) * (1 - 1.7*.12/np.pi)
    return white[..., :3], red[..., :3], blue[..., :3], d


def projection(illuminant):
    light = response @ illuminant
    return illuminant/light.max(), light/light.max()


def sky_paths(table):
    """Integrate diffuse illumination over the same tabulated water columns."""
    from roughness import fresnel

    def secant(mu):
        return 4 / np.sqrt(7 + 9 * mu**2)

    x, w = np.polynomial.legendre.leggauss(32)
    c = .5 * (x + 1.)
    weights = c * (1 - fresnel(c)) * w
    transmission = weights.sum()
    weights /= transmission
    assert abs(transmission - .933542) < 5e-7
    assert abs(weights @ secant(c) - 1.192886) < 5e-7

    # Compare against angular integration within the same LUT. This
    # isolates the light-path approximation from spectral fitting error.
    rng = np.random.default_rng(2837)
    for medium, name in enumerate(names):
        u, h, sun, view, ground, share = rng.uniform(size=(6, 4096, 1))
        depth = (2**(12*h) - 1)/16
        bed = .045 + .15*ground
        share[::2] = 0.  # Half the samples are in full shadow.

        def response(down):
            white, _, _, change = filtered(table, medium, u, depth, down, secant(view), bed)
            return white + change

        beam = response(secant(sun))
        sky = sum(p * response(s) for p, s in zip(weights, secant(c)))
        target = (1-share)*sky + share*beam
        combined = response((1-share)*1.192886 + share*secant(sun))
        old = np.sqrt(np.mean((beam-target)**2))
        rms = np.sqrt(np.mean((combined-target)**2))
        print(f'{name:8} sun path RMS {old:.7f}   mixed path RMS {rms:.7f}')
        assert rms < old


def test(path):
    table = np.fromfile(path, dtype=np.float16).reshape(3, 32, 64, 4).astype(float)
    sky_paths(table)
    rng = np.random.default_rng(334701)
    lights = {
        str(t): projection(np.expm1(1.438777e7 / (nm*6500.)) / np.expm1(1.438777e7 / (nm*t)))
        for t in (6500, 4800, 3200, 2200)
    }
    lights['sky'] = projection((550/nm)**4)
    for medium, name in enumerate(names):
        tests = {key: [] for key in lights}
        for _ in range(8):
            # Uniform in logarithmic depth, uniform in angular cosines.
            u, h, sun, view, ground = rng.uniform(size=(5, 512, 1))
            depth = (2**(12*h)-1)/16
            ss = 1/np.sqrt(1 - 9/16*(1-sun**2))
            sv = 1/np.sqrt(1 - 9/16*(1-view**2))
            bed = .045 + .15*ground
            transfer = exact(medium, u, depth, ss, sv, bed)
            w, r, b, d = filtered(table, medium, u, depth, ss, sv, bed)
            w, r, b, d = (item.reshape(-1, 3) for item in (w, r, b, d))
            for key, (spectrum, rgb) in lights.items():
                reference = (transfer * spectrum) @ response.T
                actual = w*rgb[1] + r*(rgb[0]-rgb[1]) + b*(rgb[2]-rgb[1]) + d*rgb
                diagonal = (w+d)*rgb
                tests[key].append((actual-reference, diagonal-reference))
        for key, data in tests.items():
            matrix, simple = np.concatenate(data, axis=1)
            rms = np.sqrt(np.mean(matrix**2))
            diagonal = np.sqrt(np.mean(simple**2))
            print(f'{name:8} {key:4} RMS {rms:.6f} p99 {np.percentile(abs(matrix), 99):.6f} '
                  f'worst {abs(matrix).max():.6f} diagonal RMS {diagonal:.6f}')
            assert rms < .0008 and abs(matrix).max() < .0052
            assert rms <= diagonal + 1e-10


if __name__ == '__main__':
    test(sys.argv[1])
