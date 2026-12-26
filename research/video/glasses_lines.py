"""Cross-check a focal estimate from a ridge and a line on the runway."""

import argparse

import numpy as np
from scipy.optimize import least_squares

from glasses_data import CACHE, luma
from glasses_motion import CENTRE, HALF_WIDTH, forward, perspective


def ridge_angle(rows, f, d, cx, cy):
    rays = perspective(rows[:, 2:].reshape(-1, 2, 2) - [cx, cy], f, d)
    unit = rays / np.linalg.norm(rays, axis=-1, keepdims=True)
    return np.arccos(np.clip(np.sum(unit[:, 0] * unit[:, 1], axis=1), -1, 1))


def ridge(rows, d=0., cx=640., cy=360., drift=True, initial=1100.):
    # Unknown angles within each shot are nuisance parameters. Work in the
    # logarithm to give every pair the same relative weight across focal lengths.
    groups, idx = np.unique(rows[:, 0], return_inverse=True)
    t = rows[:, 1] - rows[:, 0]
    options = [(d, 0., -.35, .35), (cx, 640., 390., 890.), (cy, 360., 0., 720.)]
    variables = [(initial, 200., 5000.)]
    variables.extend(v[1:] for v in options if v[0] is None)
    p, lo, hi = [list(z) for z in zip(*variables)]
    off = len(p)

    def decode(z):
        free = iter(z[1:off])
        return (z[0], *(next(free) if v is None else v for v, *_ in options))

    angle = ridge_angle(rows, *decode(p))
    for j in range(len(groups)):
        p.append(np.median(np.log(angle[idx == j])))
        lo.append(-8.)
        hi.append(1.)
    if drift:
        p.extend([0.] * len(groups))
        lo.extend([-.4] * len(groups))
        hi.extend([.4] * len(groups))

    def error(z):
        angle = ridge_angle(rows, *decode(z))
        ref = z[off + idx]
        if drift:
            ref += z[off + len(groups) + idx] * t
        return 300 * (np.log(angle) - ref)

    fit = least_squares(error, p, bounds=(lo, hi), loss="soft_l1")
    if not fit.success:
        raise RuntimeError(fit.message)
    return decode(fit.x), np.median(abs(fit.fun)), fit.cost


def ridge_report():
    rows = np.load(CACHE / "ridge.npy")
    for group in (rows, rows[rows[:, 0] < 170], rows[rows[:, 0] >= 170]):
        print(f"Ridge n={len(group)} times={np.unique(group[:, 0])}")
        for params in ({"drift": False}, {}, {"cx": None}, {"cx": None, "cy": None},
                       {"d": -.015}, {"d": .015}, {"d": None}):
            (f, d, x, y), med, cost = ridge(group, **params)
            print(f"{params} f={f:.1f} d={d:.5f} cx={x:.1f} cy={y:.1f} "
                  f"q50={med:.3f} cost={cost:.3f}")
    results = [ridge(rows, initial=f)[0][0] for f in (400., 800., 1600., 3200.)]
    print("Drift model d=0, varied starts", np.round(results, 2))


def line(points, d=None):
    """Fit a straight line by exact vertical residual in recorded pixels."""
    x, y = ((points - CENTRE) / HALF_WIDTH).T

    def ordinate(z, k, position):
        # Solve a*k*y^2 - y + a*(1+k*x^2) + b*x = 0 on the finite branch.
        intercept = z[0] * (1 + k * position ** 2) + z[1] * position
        root = np.sqrt(np.maximum(1 - 4 * z[0] * k * intercept, 1.e-8))
        return 2 * intercept / (1 + root)

    def residual(z):
        k = d if d is not None else z[2]
        return HALF_WIDTH * (ordinate(z, k, x) - y)

    initial = [np.median(y), 0.] + ([] if d is not None else [0.])
    result = least_squares(residual, initial, loss="cauchy", f_scale=.5)
    if not result.success:
        raise RuntimeError(result.message)
    k = d if d is not None else result.x[2]
    left, middle, right = ordinate(result.x, k, np.linspace(x.min(), x.max(), 3))
    bow = HALF_WIDTH * ((left + right) / 2 - middle)
    return k, np.median(abs(result.fun)), bow


def bar_report():
    rows = []
    with np.load(CACHE / "bar.npz") as data:
        for i, points in data.items():
            x, top, bottom = points.T
            mid = np.column_stack((x, (top + bottom) / 2))
            kt = line(np.column_stack((x, top)))[0]
            kb = line(np.column_stack((x, bottom)))[0]
            km, err, bow = line(mid)
            flat = line(mid, 0.)[1]
            rows.append([int(i), np.ptp(x), kt, kb, km, err, flat, bow])
    rows = np.asarray(rows)
    print("Runway frame, span, top/bottom/middle d, median errors free/d=0, signed bow")
    for row in rows:
        print("%d %d %+.4f %+.4f %+.4f %.3f %.3f %+.3f" % tuple(row))
    width = rows[:, 1]
    for desc, keep in (("short", width < 600), ("long", width >= 700),
                       ("widest", width >= 800), ("all", width > 0)):
        values = rows[keep, 2:]
        print(desc, len(values), "medians", np.round(np.median(values, axis=0), 4),
              "mid d 10/90", np.round(np.percentile(values[:, 2], (10, 90)), 4))


def stripe_tips(i, image, bar):
    """Find the far ends of white threshold stripes in a narrow annotated band."""
    slope = np.polyfit(bar[:, 0] - 640, bar[:, 1], 1)[0]
    x = np.arange(370, 790)
    level = np.interp(i, [4022, 4026, 4030, 4034, 4038], [415, 417, 419, 422, 425])
    y = np.rint(level + slope * (x - 640)).astype(int)
    val = image[y[None] + np.arange(-10, 11)[:, None], x].astype(float)
    dv = (val[3:] + val[2:-1] - val[1:-2] - val[:-3]) * .5
    best = np.argmax(dv - .35 * np.arange(-9, 9)[:, None] ** 2, axis=0)
    peak = dv[best, np.arange(len(x))]
    weights = np.maximum(dv - .25 * peak[None], 0.)
    offsets = np.arange(len(dv))[:, None]
    weights[abs(offsets - best) > 2] = 0.
    row = y - 8 + np.sum(offsets * weights, axis=0) / np.maximum(weights.sum(axis=0), 1.e-8)
    return np.column_stack((x + .5, row))[peak > 19]


def longitudinal(image, detector):
    """Intersect approximately longitudinal lines within the threshold region."""
    lines = detector.detect(image[385:500])[0].reshape(-1, 2, 2).astype(float)
    lines[:, :, 1] += 385
    lines = lines[np.linalg.norm(lines[:, 0] - lines[:, 1], axis=1) > 22]
    delta = lines[:, 0] - lines[:, 1]
    mid = lines.mean(axis=1)
    normal = np.column_stack((-delta[:, 1], delta[:, 0])) / np.linalg.norm(delta, axis=1)[:, None]
    approx = np.array([559., 364.])
    dist = np.sum((mid - approx) * normal, axis=1)
    keep = (abs(dist) < 12) & (mid[:, 1] > 421) & (mid[:, 0] > 305) & (mid[:, 0] < 880)
    mid, normal = mid[keep], normal[keep]

    def residual(v):
        return np.sum((mid - v) * normal, axis=1)

    fit = least_squares(residual, approx, loss="cauchy")
    if len(mid) < 3 or not fit.success:
        raise ValueError("Insufficient longitudinal lines")
    return fit.x - CENTRE


def vanishing_report():
    """Test how the second vanishing point depends on the usable bar span."""
    import cv2 as cv
    cv.setNumThreads(1)
    detector = cv.createLineSegmentDetector(cv.LSD_REFINE_STD, 1., .6, 2., 12.5)

    def straight(points):
        x, y = (points - CENTRE).T
        fit = least_squares(lambda p: y - p[0] * x - p[1], np.polyfit(x, y, 1),
                            loss="cauchy", f_scale=.5)
        if not fit.success:
            raise RuntimeError(fit.message)
        return fit.x, abs(fit.fun) < 1.5

    print("Runway focal by bar span. All, shared x, shared x plus 50, 100, 200 each side")
    rows = []
    with np.load(CACHE / "bar.npz") as data:
        for i, image in luma(4022, 4039):
            points = data[str(i)]
            bar = np.column_stack((points[:, 0], points[:, 1:].mean(axis=1)))
            tips = stripe_tips(i, image, bar)
            (slope, level), good = straight(tips)
            lo, hi = np.min(tips[good, 0]), np.max(tips[good, 0])
            v = longitudinal(image, detector)
            estimates = []
            for margin in (1280, 0, 50, 100, 200):
                mask = (bar[:, 0] >= lo - margin) & (bar[:, 0] <= hi + margin)
                (m, b), _ = straight(bar[mask])
                x = (b - level) / (slope - m)
                # Perpendicular vanishing rays have zero dot product.
                squared = -(v @ [x, m * x + b])
                estimates.append(np.sqrt(squared) if squared > 0 else np.nan)
            rows.append(estimates)
            print(i, "forward VP", np.round(v + CENTRE, 1), "f", np.round(estimates, 1))
    print("p10/50/90", np.round(np.percentile(rows, (10, 50, 90), axis=0), 2))


def verify():
    f = 1143.
    x = np.linspace(-425., 532., 130)
    for d in (-.03, .0, .03):
        raw = np.column_stack((x, 205 - .1 * x))
        panel = raw * forward(raw, d)[0] + CENTRE
        k, err, _ = line(panel)
        assert abs(k - d) < 1.e-6 and err < 1.e-5
        print(f"Line d={d} recovered {k:.7f}, median error {err:.4g} px")
    # Two fixed directions with a common time-varying pan.
    t = np.linspace(0, 1, 75)
    x = f * np.tan(.34 * np.cos(2 * np.pi * t)[:, None] + [-.14, .14])
    y = np.full_like(t, CENTRE[1])
    rows = np.column_stack((t * 0, t, x[:, 0] + CENTRE[0], y, x[:, 1] + CENTRE[0], y))
    for start in (550., 2200.):
        (est, *_), med, _ = ridge(rows, initial=start)
        assert abs(est - f) < .001 and med < .001
        print(f"Ridge f={f} start={start} recovered {est:.5f}, median error {med:.4g}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    functions = dict(ridge=ridge_report, bar=bar_report, vanishing=vanishing_report, verify=verify)
    parser.add_argument("stage", choices=functions)
    functions[parser.parse_args().stage]()
