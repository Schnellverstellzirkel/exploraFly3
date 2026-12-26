"""Measure terrain in metres. Only numerical summaries of bare-earth elevation grids."""
from argparse import ArgumentParser
from copy import copy
import ctypes as ct
from pathlib import Path

import numpy as np
from scipy import ndimage as nd
import tifffile


BINS = (.04, .25, .55, 1., 1.7, 3., 50.)
TRAIN = ("00", "01", "10", "11")
TEST = ("vatn", "olden")
EXTRA = ("fjShore", "fjMid", "olHigh", "olSlope")
SMOOTH = (0., 0., 0., .5, 0., 0., 8., 0., 0.)
PLAIN = (3.375, 1.5625, .7, .5, .04, .875, 8., 1.75, 0.)


def library(path):
    function = ct.CDLL(str(path.resolve())).synthesize
    function.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_double,
                         ct.c_double, ct.c_int, ct.c_void_p, ct.c_void_p]
    function.restype = None
    return function


class Window:
    def __init__(self, name, function, quantize=False):
        self.name = name
        self.function = function
        self.quantize = quantize
        self.water = 0.
        region, cx, cy, self.shift = (("fjord", 397000, 6879200, 2.5) if name == "vatn" or name.startswith("fj")
                                      else ("olden", 379200, 6845000, 34.05))
        self.grid = np.memmap(".cache/geology/" + region + "-h.f32", np.float32, "r",
                              shape=(4096, 4096))
        path = (".cache/geology/" + name + "DTM.tif" if name in TEST else
                ".cache/relief/olden" + name + "-DTM.tif")
        if name in EXTRA:
            path = ".cache/erosion/" + name + ".tif"
        with tifffile.TiffFile(path) as src:
            g = src.geotiff_metadata
            assert int(g["ProjectedCSTypeGeoKey"]) == 25832
            assert int(g["GTRasterTypeGeoKey"]) == 1
            assert g["ModelPixelScale"][:2] == [1., 1.]
            x0, y1 = g["ModelTiepoint"][3:5]
            z = src.asarray()[::-1]
            # One non-overlapping 1024 m square per training tile.
            s = 1024 if name == "11" else 0
            x0, y0 = x0 + s, y1 - z.shape[0] + s
            self.truth = z[s:s+1024, s:s+1024].copy()
            assert self.truth.shape == (1024, 1024) and self.truth.dtype == np.float32
        self.left = int(x0 - cx + 20480)
        self.bottom = int(y0 - cy + 20480)
        assert 10 <= self.left <= 39906 and 10 <= self.bottom <= 39906
        if name in TRAIN:
            assert x0 + 1024 <= 384000 or x0 >= 385024 or y0 + 1024 <= 6847200 or y0 >= 6848224
        # Same order of numerical operations and mask as geology/verify.py.
        z = self.truth
        y, x = np.indices(z.shape, dtype="f") + .5
        self.phase = ((x+self.left).astype(int) % 10 + 10*((y+self.bottom).astype(int) % 10)).astype("b")
        x += x0 - cx
        y += y0 - cy
        self.linear = nd.map_coordinates(self.grid, (y*.1+2048, x*.1+2048), order=1, mode="nearest")
        gy, gx = np.gradient(nd.gaussian_filter(self.linear, 4))
        self.s = np.hypot(gx, gy)
        self.ux, self.uy = gx / np.maximum(self.s, .04), gy / np.maximum(self.s, .04)
        valid = (z > 0) & (np.abs(z - nd.median_filter(z, 3)) < 12)
        self.use = nd.binary_erosion(valid, iterations=12) & (self.s > .04)
        if name in TEST:
            assert self.use.sum() == {"vatn": 796035, "olden": 812608}[name]
        self.bin = np.where(self.use, np.searchsorted(BINS, self.s, side="left"), 0).ravel()
        self.smooth = self.sample(SMOOTH)

    def sample(self, model=None):
        output = np.empty_like(self.truth)
        data = np.asarray(model, dtype=np.float64) if model is not None else None
        if data is not None:
            assert data.shape == (9,)
        self.function(self.grid.ctypes.data, self.left, self.bottom, output.shape[0], self.shift,
                      self.water, int(self.quantize), None if data is None else data.ctypes.data,
                      output.ctypes.data)
        assert np.isfinite(output).all()
        return output

    def summary(self, z, phases=None):
        """Unnormalized sums so n and RMS can be pooled between sites."""
        def count(values):
            return np.bincount(self.bin, weights=values.ravel(), minlength=8)[1:7]

        def power(values):
            return count(values * values)

        def second(d):
            a = (np.roll(z, d, 0) + np.roll(z, -d, 0) - 2*z) / (2*d)
            b = (np.roll(z, d, 1) + np.roll(z, -d, 1) - 2*z) / (2*d)
            return .5 * (power(a) + power(b))

        gy, gx = np.gradient(z)
        macro = 1. / np.sqrt(1. + self.s*self.s)
        cosine = macro * (1. + self.s * (gx*self.ux+gy*self.uy)) / np.sqrt(1. + gx*gx+gy*gy)
        angle = np.degrees(np.arccos(np.clip(cosine, -1., 1.)))
        if phases is not None:
            mask = (self.bin >= 2) & (self.bin <= 5)
            index = self.phase.ravel()[mask]
            phases[0] += np.bincount(index, weights=angle.ravel()[mask]**2, minlength=100)
            phases[1] += np.bincount(index, minlength=100)
        y, x = np.gradient(z - self.smooth)
        return np.array([count(np.ones_like(z)), power(z - self.truth), power(z - self.linear),
                         power(gx)+power(gy), power(angle), power(x*self.ux+y*self.uy),
                         power(y*self.ux-x*self.uy), *(second(d) for d in (1, 2, 4, 8))]).T


def normalized(stats):
    stats = np.vstack([stats, stats.sum(axis=0)])
    return np.sqrt(stats[:, 1:] / np.maximum(stats[:, :1], 1))


def evaluate(windows, model, phases=None):
    return sum(w.summary(getattr(w, model) if isinstance(model, str) else w.sample(model), phases)
               for w in windows)


def variation(phases):
    # Watch for a visible 10 m grid even when the average slope is correct.
    if np.min(phases[1]) < 100:
        return "n/a"
    rms = np.sqrt(phases[0] / phases[1])
    return f"{rms.std()/rms.mean():.3f}"


def report(windows):
    print("sites", " ".join(w.name for w in windows))
    print("grade    n        surface      RMSE    vsB   slope  angle    dip   across    D1     D2     D4     D8")
    fields = [("NDH", "truth"), ("bilinear", "linear"), ("bounded", "smooth"),
              ("plain", PLAIN), ("model", None)]
    phases = np.zeros((len(fields), 2, 100))
    output = [evaluate(windows, model, p) for (_, model), p in zip(fields, phases)]
    n = output[0][:, 0]
    for j, count in enumerate([*n, n.sum()]):
        if count < 1000:
            continue
        name = f">{BINS[j]:.2f}" if j < len(n) else "all"
        for (label, _), v in zip(fields, output):
            print(f"{name:6s} {count:8.0f} {label:9s}", *[f"{a:6.3f}" for a in normalized(v)[j]])
    print("grid phase angular CV", *(f"{name} {variation(p)}" for (name, _), p in zip(fields, phases)))


def fit(function):
    """Local sensitivity on distributed training subsets. One score per candidate."""
    def section(w, left, bottom):
        p = copy(w)
        p.left += left
        p.bottom += bottom
        sl = np.s_[bottom:bottom+256, left:left+256]
        for field in ("truth", "linear", "s", "ux", "uy", "smooth", "use", "phase"):
            setattr(p, field, getattr(w, field)[sl].copy())
        group = w.bin.reshape(w.truth.shape)[sl].copy()
        group[:8] = group[-8:] = 0
        group[:, :8] = group[:, -8:] = 0
        p.bin = group.ravel()
        return p

    sites = [Window(n, function) for n in TRAIN]
    offsets = [(0, 256), (256, 768), (512, 0), (768, 512)]
    windows = [section(w, x, y) for w in sites for x, y in offsets]
    raw = evaluate(windows, "truth")
    target = normalized(raw)
    weights = np.sqrt(np.append(raw[1:, 0], raw[:, 0].sum()))
    base = normalized(evaluate(windows, "linear"))
    print("training subset n", int(raw[:, 0].sum()), "angle", target[-1, 3].round(2),
          "bilinear height RMSE", base[-1, 0].round(3))
    print("frequency shape span loss relative-height-RMSE angle D1/2/4 ratios phase-CV")
    for a in (3.375, 3.625):
        for shape, span in ((0., 8.), (2.4, 8.), (2.5, 6.25), (2.5, 8.), (2.5, 10.), (8/3, 8.)):
            model = (a, 1.5625, 1. if shape else .7, .5, .04, .875, span, 1.75, shape)
            phases = np.zeros((2, 100))
            p = normalized(evaluate(windows, model, phases))
            ratio = p[1:, [3, 6, 7, 8]] / target[1:, [3, 6, 7, 8]]
            loss = np.sqrt(np.average(np.mean(np.log(ratio)**2, axis=1), weights=weights))
            print(f"{a:5.3f} {shape:.3f} {span:5.2f} {loss:.3f} {p[-1,0]/base[-1,0]:.3f}",
                  f"{p[-1,3]:5.2f}", ratio[-1, 1:].round(3), variation(phases), flush=True)


def half(path):
    """A 1 m chord and point gradient compared on a finer service request."""
    sample = ct.CDLL(str(path.resolve())).derivatives
    sample.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_double, ct.c_double,
                       ct.c_double, ct.c_void_p, ct.c_void_p]
    sample.restype = None
    for site, region, cx, cy, shift in (("vatn", "fjord", 397000, 6879200, 2.5),
                                       ("olden", "olden", 379200, 6845000, 34.05)):
        with tifffile.TiffFile(f".cache/erosion/{site}Half.tif") as src:
            g = src.geotiff_metadata
            assert int(g["ProjectedCSTypeGeoKey"]) == 25832 and int(g["GTRasterTypeGeoKey"]) == 1
            x0, y1 = g["ModelTiepoint"][3:5]
            assert g["ModelPixelScale"][:2] == [.5, .5]
            z = src.asarray()[::-1].copy()
            assert z.shape == (1024, 1024)
        left, bottom = int(x0-cx+20480), int(y1-512-cy+20480)
        base = np.memmap(f".cache/geology/{region}-h.f32", np.float32, "r", shape=(4096, 4096))
        y, x = np.indices(z.shape, dtype="f") + .5
        linear = nd.map_coordinates(base, ((bottom+y*.5)*.1, (left+x*.5)*.1), order=1)
        gy, gx = np.gradient(nd.gaussian_filter(linear, 8), .5)
        s = np.hypot(gx, gy)
        use = nd.binary_erosion((z > 0) & (np.abs(z-nd.median_filter(z, 3)) < 12),
                                iterations=24) & (s > .04)
        out = np.empty((*z.shape, 3), dtype="f")
        sample(base.ctypes.data, left, bottom, 1024, .5, shift, 0., None, out.ctypes.data)
        print(site, "metric, grade, n, slope RMS, angle RMS, angle p50/90/99, reversal %")
        for label, (dy, dx) in (("NDH", np.gradient(z, .5)), ("bilinear", np.gradient(linear, .5)),
                                ("model", np.gradient(out[:, :, 0], .5)),
                                ("analytic", (out[:, :, 2], out[:, :, 1]))):
            grade = np.hypot(dx, dy)
            dot = gx*dx + gy*dy
            cosine = (1 + dot) / np.sqrt((1 + s*s) * (1 + grade*grade))
            angle = np.degrees(np.arccos(np.clip(cosine, -1., 1.)))
            for selection, mask in (("all", use), (">1.7", use & (s > 1.7))):
                print(f"{label:8s} {selection:4s} {mask.sum():7d}",
                      f"{np.sqrt(np.mean(grade[mask]**2)):.3f}",
                      f"{np.sqrt(np.mean(angle[mask]**2)):.2f}",
                      np.percentile(angle[mask], [50, 90, 99]).round(2),
                      f"{100 * np.mean(dot[mask] < 0):.3f}")


def mesh(path, w):
    """Sample the regular triangles from Relief::create at NDH pixel centres."""
    sample = ct.CDLL(str(path.resolve())).vertices
    sample.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_int,
                       ct.c_double, ct.c_int, ct.c_void_p]
    sample.restype = None
    divisions = 16
    cells = (w.truth.shape[0] + 18) // 10
    size = divisions*cells + 1
    vertices = np.empty((size, size), dtype="f")
    sample(w.grid.ctypes.data, w.left//10, w.bottom//10, size, divisions, w.shift, int(w.quantize),
           vertices.ctypes.data)
    assert np.isfinite(vertices).all()
    model = w.sample()
    print(w.name, "spacing, angle RMS, height RMSE, analytic height difference p50/95/99")
    for d in (1, 2, 4, 8, 16):
        step = 10. / d
        z = vertices[::divisions//d, ::divisions//d]
        t = np.arange(w.truth.shape[0], dtype="f") + .5
        y, x = ((w.bottom % 10+t)/step)[:, None], ((w.left % 10+t)/step)[None, :]
        i, j = x.astype(int), y.astype(int)
        fx, fy = x-i, y-j
        a, b, c, e = z[j, i], z[j, i+1], z[j+1, i], z[j+1, i+1]
        h = np.where(fy < fx, a+fx*(b-a)+fy*(e-b), a+fy*(c-a)+fx*(e-c))
        stats = normalized(w.summary(h))[-1]
        p = np.percentile(np.abs(h-model)[w.use], [50, 95, 99])
        print(f"{step:6.3f} {stats[3]:6.3f} {stats[0]:6.3f}", p.round(3))


def blocks(w):
    """Compare local agreement, giving each adequately covered block one vote."""
    def pool(a):
        return a.reshape(16, 64, 16, 64).sum(axis=(1, 3))

    n = pool(w.use)
    keep = n >= 1024

    def rms(a):
        return np.sqrt(pool(w.use*a*a)[keep] / n[keep])

    def angles(z):
        y, x = np.gradient(z)
        cosine = (1+w.s*(x*w.ux+y*w.uy)) / np.sqrt((1+w.s*w.s)*(1+x*x+y*y))
        return rms(np.degrees(np.arccos(np.clip(cosine, -1., 1.))))

    s = w.sample()
    truth = angles(w.truth)
    baseline = np.abs(angles(w.linear)-truth)
    model = np.abs(angles(s)-truth)
    print(w.name, keep.sum(), "blocks · absolute angle gap p50/p90 B, S",
          np.percentile(baseline, [50, 90]).round(2), np.percentile(model, [50, 90]).round(2),
          "· S smaller gap %", round(100*np.mean(model < baseline), 1),
          "· S lower height RMSE %", round(100*np.mean(rms(s-w.truth) < rms(w.linear-w.truth)), 1))


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--library", type=Path, default=Path("build-erosion/erosion-sample.so"))
    parser.add_argument("--quantize", action="store_true")
    modes = parser.add_mutually_exclusive_group()
    for choice in ("train", "fit", "extra", "half", "mesh", "blocks"):
        modes.add_argument("--"+choice, action="store_true")
    args = parser.parse_args()
    function = library(args.library)
    if args.quantize and (args.fit or args.half):
        parser.error("Fit and half use the unquantized survey.")
    if args.fit:
        fit(function)
    elif args.half:
        half(args.library)
    elif args.mesh:
        for name in TEST:
            mesh(args.library, Window(name, function, args.quantize))
    elif args.blocks:
        for name in TEST + EXTRA:
            blocks(Window(name, function, args.quantize))
    elif args.train:
        report([Window(n, function, args.quantize) for n in TRAIN])
    else:
        for name in EXTRA if args.extra else TEST:
            report([Window(name, function, args.quantize)])
