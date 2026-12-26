"""Independent checks for the offline profile integrator."""
from time import perf_counter_ns
import numpy as np
from scipy import ndimage
from align import NOMINAL, Grid, Survey, directions
from marks import SKYLINE


def peak(field, step, eye, ray):
    """Enumerate all grid crossings, then recover the quadratic from three samples."""
    size = len(field)
    u, v, low, high = ray
    x, y, z = eye
    planes = np.arange(size)*step
    breaks = [low, high]
    for pos, angle in [(x, u), (y, v)]:
        if angle:
            cuts = (planes - pos) / angle
            breaks.extend(cuts[(cuts > low) & (cuts < high)])
    bounds = np.unique(breaks)
    left, right = bounds[:-1], bounds[1:]
    mid = .5*(left + right)
    valid = ((x + u*mid >= 0) & (x + u*mid <= planes[-1]) &
             (y + v*mid >= 0) & (y + v*mid <= planes[-1]) & (right-left > 1e-10))
    if not valid.any():
        return -np.inf
    a, b = left[valid], right[valid]

    def altitude(t):
        h = ndimage.map_coordinates(field, [(y + v*t)/step, (x + u*t)/step],
                                    order=1, mode="nearest", output=float)
        return h - z - t*t/12742000.

    ha, hb = altitude(a), altitude(b)
    maximum = max((ha/a).max(), (hb/b).max())
    m = .5*(a + b)
    hm = altitude(m)
    # H(t) = A + B*t + C*t². Stationary H(t)/t obeys t² = A/C.
    c = 2*(ha + hb - 2*hm)/(b - a)**2
    constant = hm - m*((hb - ha)/(b - a) - c*m)
    interior = (c < 0) & (constant < c*a*a) & (constant > c*b*b)
    if interior.any():
        root = np.sqrt(constant[interior] / c[interior])
        maximum = max(maximum, (altitude(root)/root).max())
    return maximum


def check():
    rng = np.random.default_rng(1267)
    bearings = np.r_[np.arange(0., 360., 45.), rng.uniform(0., 360., 128)]
    vectors = np.column_stack((np.sin(np.radians(bearings)), np.cos(np.radians(bearings))))
    vectors[abs(vectors) < 1e-12] = 0.
    worst = 0.
    count = 0
    for step in (10., 40.):
        n = 9
        field = rng.uniform(-5., 30., (n, n)).astype("f")
        area = Grid((0., 0.), step, field)
        size = len(bearings)
        for x, y in ((4, 4), (0, 3), (3.125, 3.75), (8, 8), (-1, 5), (9.5, 6.1)):
            eye = np.array([x*step, y*step, 32.5])
            low = rng.uniform(.01, 1.5*step, size)
            high = rng.uniform(1.6*step, 15*step, size)
            rays = np.column_stack((vectors, low, high))
            actual = area.trace(eye, rays)[:, 0]
            reference = np.array([peak(field, step, eye, ray) for ray in rays])
            ok = np.isfinite(reference)
            if not np.array_equal(ok, np.isfinite(actual)):
                raise AssertionError("Ray clipping mismatch")
            worst = max(worst, abs(actual[ok] - reference[ok]).max())
            count += len(rays)
    # Two equal-altitude endpoints and a tall saddle. The maximum is strictly
    # inside the cell. Checking only at the crossings would miss it entirely.
    field = np.array([[0, 10], [10, 0]], dtype="f")
    eye = np.array([0., 0., 1.])
    ray = np.array([[np.sqrt(.5), np.sqrt(.5), .1, 10.]])
    slope, distance = Grid((0, 0), 10., field).trace(eye, ray)[0]
    expected = peak(field, 10., eye, ray[0])
    if not .1 < distance < 10 or abs(expected - slope) > 1e-10 or worst > 1e-10:
        raise AssertionError("Bilinear maximum mismatch")
    print("%d rays, worst slope error %.2g, saddle maximum at %.4f m" % (count, worst, distance))


def timed(function, samples):
    values = []
    for i in range(-5, samples):
        start = perf_counter_ns()
        result = function()
        if i >= 0:
            values.append((perf_counter_ns() - start) * 1e-6)
    return result, np.percentile(values, [50, 95, 99])


def survey_comparison():
    far = Survey().far
    q = NOMINAL
    u, v, w = directions(q, *SKYLINE.T)
    rho = np.hypot(u, v)
    low, high = 9500., 80000.
    exact, costs = timed(lambda: far.residual(q, SKYLINE, low, high), 180)
    print("DDA 68 rays, ms median/p95/p99", np.round(costs, 4))
    # Uniform-distance quadrature controls, for the same bounds and surface.
    for step, samples in ((160, 60), (40, 35), (5, 8)):
        t = np.r_[np.arange(low, high, step), high]
        x = (q[0] - far.base[0] + np.outer(u/rho, t))/far.pitch
        y = (q[1] - far.base[1] + np.outer(v/rho, t))/far.pitch

        def sample():
            h = ndimage.map_coordinates(far.field, [y, x], order=1, cval=-np.inf)
            slopes = (h.astype(float) - q[2] - t*t/12742000.)/t
            return slopes.max(axis=1)*rho - w

        result, costs = timed(sample, samples)
        error = np.percentile(abs(result - exact), [50, 90, 100])
        print("%3d m sample, ms median/p95/p99" % step, np.round(costs, 4),
              "pixel error median/p90/max", np.round(error, 4))


if __name__ == "__main__":
    check()
    survey_comparison()
