"""Measure terrain-normal angular energy relative to the engine climate atlas."""
from argparse import ArgumentParser
import ctypes as ct
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

from analyze import Window, library, TEST, EXTRA


def heights(w, path):
    f = ct.CDLL(str(path.resolve())).derivatives
    f.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_double, ct.c_double,
                  ct.c_double, ct.c_void_p, ct.c_void_p]
    f.restype = None
    data = np.empty((*w.truth.shape, 3), dtype="f")
    f(w.grid.ctypes.data, w.left, w.bottom, w.truth.shape[0], 1., w.shift, 0., None, data.ctypes.data)
    return data


def chart(w, x, y):
    """Match the 20 m centred difference and equal-area RG8 packing in relief.comp."""
    j, i = np.s_[w.bottom // 10 - 2:w.bottom // 10 + 106], np.s_[w.left // 10 - 2:w.left // 10 + 106]
    h = np.rint((w.grid[j, i] - w.shift)*16) / 16
    gy, gx = np.gradient(h, 10)
    z = 1 / np.sqrt(1 + gx*gx + gy*gy)
    scale = z / np.sqrt(1+z)
    qx, qy = 2 + (x + w.left % 10)*.1, 2 + (y + w.bottom % 10)*.1

    def unpack(d):
        codes = np.rint((d*scale)*127.) + 128
        return (nd.map_coordinates(codes, (qy, qx), order=1, mode="nearest")-128) / 127

    a, b = unpack(gx), unpack(gy)
    c = 1 - a*a - b*b
    r = np.sqrt(np.maximum(1.e-6, 1+c))
    return a*r, b*r, c


def moments(axis, dx, dy, mask):
    """Resolve the spherical log of the normal in the dip and strike directions."""
    a, b, c = axis
    s = np.maximum(1.e-6, np.hypot(a, b))
    dip = c*(a*dx+b*dy)/s-s
    cross = (a*dy-b*dx)/s
    # Vector lengths cancel here. atan2 remains accurate for small angles and
    # avoids the infinite projected slope of a 90 degree normal difference.
    t = np.hypot(dip, cross)
    angle = np.degrees(np.arctan2(t, a*dx+b*dy+c))
    k = angle / np.maximum(t, 1.e-6)
    return np.asarray([[m.sum(), np.sum((dip[m]*k[m])**2, dtype="d"),
                        np.sum((cross[m]*k[m])**2, dtype="d")] for m in mask])


def box(z, pixels):
    """Gradient averaged over a square of pixels 1 m apart, bilinear DTM."""
    def chord(a, axis):
        d = np.roll(a, -pixels, axis) - a
        line = np.full(pixels+1, 1./pixels**2)
        line[0] *= .5
        line[-1] *= .5
        return nd.correlate1d(d, line, axis=1-axis, origin=-(len(line)//2))

    return chord(z, 1), chord(z, 0)


def rows(w, data):
    y, x = np.indices(w.truth.shape, dtype="f") + .5

    def get_axis(shift):
        axis = chart(w, x+shift, y+shift)
        c = axis[2]
        return axis, (w.use & (c >= .2) & (c < .55), w.use & (c >= .72) & (c < .93))

    axis, groups = get_axis(0)
    out = [moments(axis, data[..., 1], data[..., 2], groups)]
    for p in (1, 2, 4, 5, 10):
        axis, groups = get_axis(.5*p)
        for z in (w.truth, data[..., 0], w.linear):
            out.append(moments(axis, *box(z, p), groups))
    return np.asarray(out)


def report(t):
    print("XY width m | NDH or analytic point RMS total dip cross | model | linear | uncorrelated room")
    for group, name in enumerate(("cliff", "shelf")):
        print(name)
        s = t[:, group]
        if s[:, 0].min() == 0:
            print("Insufficient samples")
            continue
        print("n =", s[0, 0], "  ", end="")
        a = s[:, 1:] / s[:, :1]
        a = np.column_stack((a.sum(axis=1), a))
        print("analytic RMS", np.sqrt(a[0]).round(2))
        for p, (n, m, l) in zip((1, 2, 4, 5, 10), a[1:].reshape(-1, 3, 3)):
            print(f"{p:2d}", *(np.sqrt(power).round(2) for power in (n, m, l, np.maximum(0, n-m))))


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--library", type=Path, default=Path("build-erosion/erosion-sample.so"))
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()
    function = library(args.library)
    total = 0
    for name in TEST + (EXTRA if args.all else ()):
        w = Window(name, function)
        value = rows(w, heights(w, args.library))
        total += value
        print(name, flush=True)
        report(value)
    print("pooled")
    report(total)
