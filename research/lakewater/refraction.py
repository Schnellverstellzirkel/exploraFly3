"""Compare a single bounded secant step with first-hit tracing on the same field.

Run after dumping a 4096² region via build/waterfieldaudit. Uses no photos.
"""
import sys
import numpy as np


def audit(filename):
    data = np.fromfile(filename, dtype=np.uint8).reshape((1024, 1024, 4))
    rng = np.random.default_rng(216091)

    def depth(uv):
        u, v = np.clip(uv, 0., 1023.)
        x = np.minimum(u.astype(int), 1022)
        y = np.minimum(v.astype(int), 1022)
        tx, ty = (u - x)[..., None], (v - y)[..., None]
        a = data[y, x, :2] * (1.-tx) + data[y, x+1, :2] * tx
        b = data[y+1, x, :2] * (1.-tx) + data[y+1, x+1, :2] * tx
        r = (a*(1.-ty) + b*ty)/255.
        return (576*r[..., 0]**2 - 64) * r[..., 1]**2

    positions = rng.uniform(0., 1023., (2, 200000))
    d = depth(positions)
    valid = np.flatnonzero((d>.05) & (d<96.))
    rng.shuffle(valid)
    positions = positions[:, valid[:8192]]
    d = d[valid[:8192]]
    phi = rng.uniform(0., 2*np.pi, len(d))
    cosine = rng.uniform(.0, 1., len(d))
    sin = .75 * np.sqrt(1.-cosine**2)
    slope = sin/np.sqrt(1.-sin**2)
    direction = np.array([np.cos(phi), np.sin(phi)])*slope/40.
    lo = np.zeros_like(d)
    hi = np.full_like(d, np.inf)
    # First crossing in a bounded interval, bisected to sub-mm accuracy.
    for i in range(1, 257):
        t = i*d/64
        inside = t < depth(positions+direction*t)
        hi = np.where((hi == np.inf) & ~inside, t, hi)
        lo = np.where(hi == np.inf, t, lo)
    found = np.isfinite(hi)
    hi = np.minimum(hi, 4*d)
    for _ in range(20):
        mid = .5*(lo+hi)
        inside = mid < depth(positions+direction*mid)
        lo = np.where(inside, mid, lo)
        hi = np.where(inside, hi, mid)
    exact = .5*(lo+hi)
    target = depth(positions+direction*d)
    w = np.clip((d-48)/48, 0., 1.)
    w = w*w*(3.-2*w)

    def secant(next_depth):
        project = d*d/np.maximum(.25*d, 2*d-next_depth)
        return w*d + (1.-w)*project

    print(f'{len(d)} incident rays, {np.sum(~found)} truncated at four times vertical depth')
    for label, h in [('vertical', d), ('one step', np.maximum(0., target)),
                     ('clamped', secant(np.maximum(0., target))),
                     ('signed', secant(target))]:
        error = abs(h-exact)
        print(f'{label:10s} median {np.median(error):.4f} m, p95 {np.percentile(error,95):.3f} m',
              end='')
        for m in (5, 20):
            residual = np.exp(-h/m)-np.exp(-exact/m)
            print(f', T({m}m) RMS {np.sqrt(np.mean(residual**2)):.5f}', end='')
        print()


if __name__ == '__main__':
    audit(sys.argv[1])
