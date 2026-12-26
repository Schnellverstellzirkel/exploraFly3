"""Finite-footprint response against an independent tangent-plane quadrature."""
import ctypes as ct
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

from analyze import Window, library
from filtering import derivative
from normals import chart


def norm(v):
    return v / np.maximum(1.e-9, np.linalg.norm(v, axis=-1, keepdims=True))


def dot(a, b):
    return np.sum(a*b, axis=-1)


def step(s, x0, x1):
    t = np.clip((s-x0)/(x1-x0), 0., 1.)
    return t*t*(3.-2.*t)


def unpack(p):
    z = 1.-dot(p, p)
    return np.concatenate((p*np.sqrt(1.+z)[..., None], z[..., None]), axis=-1)


def pack(n):
    return n[..., :2] / np.sqrt(1.+n[..., 2, None])


def sample(a, x, y):
    return np.stack([nd.map_coordinates(a[..., k], (y, x), order=1, mode="nearest")
                     for k in range(a.shape[-1])], axis=-1)


def angles(a, b):
    return np.degrees(2*np.arcsin(np.minimum(1., .5*np.linalg.norm(a-b, axis=-1))))


def mesh(w, path, x, y):
    """SW–NE triangle slopes at the 2.5 m pitch, over a 200 m square."""
    f = ct.CDLL(str(path.resolve())).vertices
    f.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_int, ct.c_double,
                  ct.c_int, ct.c_void_p]
    f.restype = None
    z = np.empty((81, 81), dtype="f")
    f(w.grid.ctypes.data, w.left//10, w.bottom//10, 81, 4, w.shift, 0, z.ctypes.data)
    i, j = (x/2.5).astype(int), (y/2.5).astype(int)
    lower = (x/2.5-i) >= (y/2.5-j)
    p, q, r, s = z[j, i], z[j, i+1], z[j+1, i], z[j+1, i+1]
    dx = np.where(lower, q-p, s-r)
    dy = np.where(lower, s-q, r-p)
    return norm(np.stack((-dx, -dy, np.full_like(dx, 2.5)), axis=-1))


def levels(tex, x, y):
    data = []
    for i in range(4):
        stride = 2 << i
        tx = np.rint(x*256./stride)/256.
        ty = np.rint(y*256./stride)/256.
        data.append(sample(tex[::stride, ::stride], tx, ty))
    return np.stack(data, axis=1)


def interpolate(texels, level):
    ring = np.minimum(2, level.astype(int))
    ix = np.arange(len(level))
    lo, hi = texels[ix, ring], texels[ix, ring+1]
    return lo + (hi-lo)*step(level-ring, 0., 1.)[:, None]


def trial(w, path):
    rng = np.random.RandomState(7978)
    n, size, res = 8000, 1281, 64./10.
    y, x = np.indices((size, size), dtype="f") / res
    w.left += 400
    w.bottom += 400
    a, b, c = chart(w, x-w.left%10, y-w.bottom%10)
    macro = np.stack((-a, -b, c), axis=-1)
    g = derivative(w, path, size, 64)
    detail = norm(np.concatenate((-g, np.ones((size, size, 1), dtype="f")), axis=-1))
    s = .65*step(dot(macro, detail), -1., 0.)
    target = norm(macro + (detail-macro)*s[..., None])
    tex = np.rint(pack(target)*127.)/127.
    x, y = rng.uniform(16., 184., (2, n))
    axis = norm(sample(macro, x*res, y*res))
    close = norm(sample(target, x*res, y*res))
    u = norm(np.cross(axis, [0., 0., 1.]))
    v = np.cross(axis, u)
    geom = mesh(w, path, x, y)
    a = rng.uniform(0., 2*np.pi, (n, 1))
    t = u*np.cos(a) + v*np.sin(a)
    t = norm(t-geom*dot(t, geom)[:, None])
    b = np.cross(geom, t)
    texels = levels(tex, x*res, y*res)
    centre = pack(axis)
    print(w.name, "distance incidence · pitch p50/p95 · angular RMS point, climate differential,"
          " exact differential, two taps, three taps · p95 filtered cases")
    for d in (10., 40., 110., 210.):
        raw = d*2*np.tan(np.radians(61/2))/1080.
        for cosine in (.95, .4, .1, .04, .015):
            view = cosine*geom + np.sqrt(1.-cosine*cosine)*t

            def width(normal):
                nv = dot(normal, view)
                trace = 1. - view[:, 2]**2 + 2.*nv*view[:, 2]*normal[:, 2]
                return raw*np.sqrt(.5*np.maximum(0., trace)/np.maximum(nv*nv, 1.e-9))

            def approximate(p):
                level = np.clip(np.log2(np.maximum(d+5., 64*p)*64./1270.), 0., 4.)
                weight = (1-step(p, .75, 3.))*(1-step(level, 3., 4.))
                return unpack(centre + (interpolate(texels, level)-centre)*weight[:, None])

            # Integrate each ray on the visible facet's local plane. This
            # tests signal filtering, excluding visibility and curvature.
            expected = 0
            for i in range(6):
                for j in range(6):
                    dp = ((i-2.5)*t[:, :2]/cosine + (j-2.5)*b[:, :2])*(raw/6.)
                    expected += sample(target, (x+dp[:, 0])*res, (y+dp[:, 1])*res)
            # Apply the same distance fade to isolate the filter response.
            radial = 1.-step(np.log2((d+5.)*64./1270.), 3., 4.)
            expected = unpack(centre + (pack(norm(expected))-centre)*radial)
            point = unpack(centre + (pack(close)-centre)*radial)

            def directional(taps=2):
                dp = (raw*np.sqrt(1.-cosine*cosine)/cosine)*view[:, :2]
                span = np.linalg.norm(dp, axis=-1)
                k = step(span, .3, .75)
                dp *= k[:, None]
                level = np.clip(np.log2(np.maximum(d+5.+.288675*k*span, 64.*raw)*64./1270.),
                                0., 4.)

                def projected(u):
                    data = levels(tex, (x+dp[:, 0]*u)*res, (y+dp[:, 1]*u)*res)
                    return interpolate(data, level)

                if taps == 2:
                    e = .5*(projected(-.288675)+projected(.288675))
                else:
                    e = (5./18.)*(projected(-.3873)+projected(.3873))+(4./9.)*projected(0.)
                weight = (1-step(span, 6., 12.))*(1-step(level, 3., 4.))*(1-step(raw, .75, 3.))
                return unpack(centre+(e-centre)*weight[:, None])

            wc, we = width(axis), width(geom)
            cases = point, approximate(wc), approximate(we), directional(), directional(3)
            errors = np.asarray([angles(q, expected) for q in cases])
            assert np.isfinite(errors).all()
            print(f"{d:4.0f} {cosine:5.3f}", np.percentile(we, [50, 95]).round(3),
                  np.sqrt(np.mean(errors**2, axis=1)).round(2),
                  np.percentile(errors[1:], 95, axis=1).round(2), flush=True)


if __name__ == "__main__":
    path = Path("build-erosion/erosion-sample.so")
    for site in ("vatn", "olden"):
        trial(Window(site, library(path)), path)
