"""Infer road alignments, pavement widths and shoulders in a metric survey."""

import argparse
from pathlib import Path

import numpy as np
import shapefile
from kerdata import across, along, start
from pyproj import Transformer
from returns import SOUTH, WEST, N
from scipy import ndimage as nd
from scipy.spatial import cKDTree

STEP = 5.0
STATION = np.arange(-24.0, 24.01, 0.5)
ORIGIN = np.array([WEST, SOUTH])


def groups(mask):
    return np.flatnonzero(np.diff(np.r_[False, mask, False])).reshape(-1, 2)


def smooth_path(xy, sigma):
    # Linear extrapolation preserves the station of each endpoint.
    r = int(np.ceil(4 * sigma))
    before = np.arange(-r, 0)[:, None] * (xy[1] - xy[0]) + xy[0]
    after = np.arange(1, r + 1)[:, None] * (xy[-1] - xy[-2]) + xy[-1]
    return nd.gaussian_filter1d(np.vstack([before, xy, after]), sigma, axis=0)[r:-r]


def tiger(source):
    tx = Transformer.from_crs(4269, 26914, always_xy=True)
    survey = np.column_stack([across, along])
    lo = ORIGIN - 64
    hi = ORIGIN + N + 64
    corners = (
        start
        + np.array([[lo[0], lo[1]], [hi[0], lo[1]], [lo[0], hi[1]], [hi[0], hi[1]]]) @ survey.T
    )
    lon, lat = tx.transform(*corners.T, direction="INVERSE")
    box = (lon.min(), lat.min(), lon.max(), lat.max())
    with shapefile.Reader(str(source)) as sf:
        for record in sf.iterShapeRecords(bbox=box):
            form = record.record.MTFCC
            if form not in ("S1200", "S1400", "S1740"):
                continue
            coordinates = np.array(record.shape.points)
            pos = (np.column_stack(tx.transform(*coordinates.T)) - start) @ survey
            for part in np.split(pos, record.shape.parts[1:]):
                station = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(part, axis=0), axis=1))]
                if station[-1] < 18:
                    continue
                t = np.linspace(0.0, station[-1], 1 + int(np.ceil(station[-1] / STEP)))
                p = np.column_stack([np.interp(t, station, v) for v in part.T])
                inside = np.all((p >= lo) & (p < hi), axis=1)
                for i, j in groups(inside):
                    if j - i >= 4:
                        yield form, record.record.FULLNAME, smooth_path(p[i:j], 1.04)


def routes(source):
    # Public road layers can contain several names for one stretch.
    # Preserve new branches while discarding collinear aliases.
    accepted = []
    for form, name, xy in sorted(tiger(source), key=lambda q: (q[0], -len(q[2]))):
        tangent = direction(xy)
        if accepted:
            prev = np.vstack(accepted)
            gap, idx = cKDTree(prev[:, :2]).query(xy)
            aligned = np.abs((tangent * prev[idx, 2:]).sum(axis=1)) > 0.96
            keep = ~(aligned & (gap < 2.98))
        else:
            keep = np.ones(len(xy), dtype=bool)
        for i, j in groups(keep):
            if j - i < 4:
                continue
            accepted.append(np.column_stack([xy[i:j], tangent[i:j]]))
            yield form, name, xy[i:j]


def direction(xy):
    step = np.gradient(xy, axis=0)
    return step / np.maximum(np.linalg.norm(step, axis=1, keepdims=True), 0.001)


def lateral(xy):
    tangent = direction(xy)
    return tangent[:, ::-1] * [1, -1]


def sample(layer, xy, order=1):
    return nd.map_coordinates(
        layer,
        (xy - ORIGIN - 0.5)[..., ::-1].transpose(2, 0, 1),
        order=order,
        cval=0.0,
        output=np.float32,
    )


def pavement(rgbir):
    red, green, blue, ir = np.moveaxis(rgbir, -1, 0)
    ndvi = (ir - red) / (ir + red + 1.0)
    # The shoulder may be pale aggregate. Dry soil also has low NDVI,
    # but usually reflects noticeably less blue than the road binder.
    neutral = np.clip((blue - 0.73 * red) / (1.0 + red) * 5.0, 0.0, 1.0)
    pigment = np.clip((0.056 - ndvi) / 0.101, 0.0, 1.0)
    known = np.clip((ir - 38.0) / 56.0, 0.0, 1.0)
    bright = np.clip((green - 68.0) / 66.0, 0.0, 1.0)
    return (0.48 + 0.52 * neutral) * pigment * (0.5 + 0.5 * bright) * known


def profiles(spectra, top, ground, xy):
    q = xy[:, None] + STATION[None, :, None] * lateral(xy)[:, None]
    rgba = np.stack([sample(spectra[:, :, c], q) for c in range(4)], axis=2)
    height = sample(top, q, 0) - sample(ground, q, 0)
    open_sky = ~(height > 1.3)
    known = (rgba[:, :, 3] > 0.0) & open_sky
    return np.where(known, pavement(rgba), 0.36), known


def follow(profile, form, check):
    # Optimize centre and half-width jointly along the road. Penalize
    # abrupt changes to either boundary, even under a gap in the survey.
    highway = form == "S1200"
    private = form == "S1740"
    goal = 8.5 if highway else 2.0 if private else 3.0
    widths = np.arange(5.0, 12.51, 0.5) if highway else np.arange(1.0, 5.51, 0.5)
    offsets = np.arange(-8.0, 8.01, 0.5)
    cx, half = np.meshgrid(offsets, widths, indexing="ij")
    a, b = np.rint((np.stack([cx - half, cx + half]) + 24) * 2).astype(int)
    probe = profile.copy()
    test = np.arange(len(probe)) % 5 == 2
    if check:
        probe[test] = 0.5
    # Half weight at each boundary avoids a quarter-metre lateral bias.
    strips = 0.5 * (probe[:, 1:] + probe[:, :-1]) - 0.5
    integral = np.column_stack([np.zeros(len(probe)), np.cumsum(strips, axis=1)])
    inside = integral[:, b] - integral[:, a]
    border = integral[:, a] - integral[:, a - 4] + integral[:, b + 4] - integral[:, b]
    unary = inside - 0.56 * border
    prior = 0.033 * cx * cx + (0.23 if highway else 0.57) * (half - goal) ** 2
    cost = unary - prior
    di, dj = np.mgrid[-2:3, -1:2]
    transition = -(0.55 * di * di + 0.76 * dj * dj)
    for i in range(1, len(cost)):
        cost[i] += nd.grey_dilation(
            cost[i - 1], structure=transition, mode="constant", cval=-np.inf
        )
    path = np.empty((len(cost), 2), int)
    path[-1] = np.unravel_index(cost[-1].argmax(), cx.shape)
    for i in range(len(cost) - 2, -1, -1):
        a, b = path[i + 1]
        x = di + a
        y = dj + b
        ok = (x >= 0) & (y >= 0) & (x < cx.shape[0]) & (y < cx.shape[1])
        options = cost[i, x[ok], y[ok]] + transition[ok]
        k = options.argmax()
        path[i] = (x[ok][k], y[ok][k])
    shift = nd.gaussian_filter1d(offsets[path[:, 0]], 1.95)
    size = nd.gaussian_filter1d(widths[path[:, 1]], 3.75)
    return shift, size, goal, test


def support(profile, known, shift, size):
    middle = (
        np.clip((size[:, None] + 0.25 - np.abs(STATION - shift[:, None])) * 2.0, 0.0, 1.0) * known
    )
    return ((profile - 0.5) * middle).sum(axis=1), middle.sum(axis=1)


def continuity(score, known, half, form, xy, ground):
    # Lack of returns under foliage is weak evidence. Keep short shaded
    # spans on supported routes but respect long stretches of open grass.
    confidence = np.minimum(1.0, known / (4 * half))
    evidence = nd.gaussian_filter1d(confidence * score, 4)
    seen = nd.gaussian_filter1d(confidence, 4)
    active = (evidence > (0.37 if form == "S1200" else 0.42) * seen) & (seen > 0.22)
    for i, j in groups(~active):
        if (
            i
            and j < len(score)
            and j - i <= 11
            and (np.mean(confidence[i:j]) < 0.55 or np.mean(score[i:j]) > 0.31)
        ):
            active[i:j] = True
        if i and j < len(score) and np.all(active[i:j]):
            # Only carry through an occlusion when the measured grade can
            # support a road. A deep channel needs a separate bridge.
            z = sample(ground, xy[i - 1 : j + 1, None], 0)[:, 0]
            line = np.linspace(z[0], z[-1], len(z))
            if not np.all(np.isfinite(z)) or np.max(np.abs(z - line)) > 1.5:
                active[i:j] = False
    return active


def grade(cache, source, check, verbose):
    def load(name):
        return np.load(cache / (name + ".npy"), mmap_mode="r")

    spectra, top, ground = load("spectra"), load("top"), load("ground")
    result = []
    tests = []
    for form, name, xy in routes(source):
        profile, known = profiles(spectra, top, ground, xy)
        shift, size, base, test = follow(profile, form, check)
        before, n0 = support(profile, known, np.zeros(len(shift)), np.full(len(size), base))
        after, n1 = support(profile, known, shift, size)
        if check:
            tests.append(
                np.column_stack([before, n0, after, n1, (profile * known).sum(axis=1)])[test]
            )
        score = (after + 0.5 * n1) / np.maximum(1, n1)
        smooth = xy + lateral(xy) * shift[:, None]
        active = continuity(score, n1, size, form, smooth, ground)
        active &= np.all((smooth >= ORIGIN) & (smooth < ORIGIN + N), axis=1)
        for i, j in groups(active):
            if j - i < 5:
                continue
            road = smooth[i:j]
            if verbose or j - i > 145:
                print(
                    form,
                    name,
                    j - i,
                    "width",
                    round(np.median(2 * size[i:j]), 2),
                    "shift",
                    round(np.median(shift[i:j]), 2),
                    "support",
                    round(np.mean(score[i:j]), 3),
                    road[0].round(),
                    road[-1].round(),
                )
            result.append((road, size[i:j], form))
    if check:
        a, b, c, e, positive = np.vstack(tests).T

        def f1(gain, area):
            return round((2 * gain.sum() + area.sum()) / (positive.sum() + area.sum()), 4)

        print("soft overlap", f1(a, b), "to", f1(c, e))
        print(
            len(a),
            "withheld sections",
            round(0.50 + a.sum() / b.sum(), 4),
            int(b.sum()),
            "to",
            round(0.50 + c.sum() / e.sum(), 4),
            int(e.sum()),
        )
    print(
        "traces",
        len(result),
        "length (m)",
        round(sum(np.linalg.norm(np.diff(q, axis=0), axis=1).sum() for q, _, _ in result)),
    )
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    records = grade(args.cache, args.source, args.check, args.verbose)
    if not args.check:
        np.savez(
            args.cache / "routes.npz",
            *[
                np.column_stack([q, width, np.full(len(q), int(form[1:]))])
                for q, width, form in records
            ],
        )
