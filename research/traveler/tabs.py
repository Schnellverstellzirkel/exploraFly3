"""Triangulate the two short side retainers and compare their moving profiles.

Pass the same pre-fit sections to all films. See tabs.md.
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.optimize import least_squares

from research.traveler import bond, compare, contours, eye_survey, glaze, screen

FRAME = np.arange(compare.FRAMES)
STATION = np.arange(400, 601) / 50
OFFSET = np.arange(-44, 101)
ZONES = ((8, 9), (9, 10.6), (10.6, 12.01), (8, 12.01))
CHECK = (FRAME // 30 % 3 == 1) | ((FRAME >= 864) & (FRAME <= 876))
PROBES = (
    0,
    82,
    216,
    353,
    465,
    468,
    522,
    624,
    680,
    722,
    777,
    782,
    790,
    830,
    845,
    852,
    858,
    862,
    869,
    873,
    889,
    905,
    918,
    925,
)
# Hand sightings of the end folds, in native pilot pixels. These constrain
# distance *along* each line, which the dark-edge observations cannot.
CORNERS = (
    [(465, 739, 167), (468, 694, 163), (782, 283, 246), (790, 283, 262), (830, 225, 299)],
    [(465, 661, 100), (468, 611, 91), (782, 182, 168), (790, 182, 181), (830, 114, 222)],
    [(465, 604, 54), (468, 549, 44), (790, 114, 134), (830, 44, 174)],
    [(465, 555, 11), (468, 497, 1), (782, 38, 67), (790, 37, 82)],
)


def project(seed, xyz):
    return eye_survey.project(seed, xyz[:, [0, 2, 1]] * [1, -1, 1])


def normal(d):
    return d[..., ::-1] * [-1, 1] / np.linalg.norm(d, axis=-1, keepdims=True)


def detect(rgb, valid):
    # A thin dark run with brighter pixels on both sides. Measure the
    # centre subpixel peak. The second tab has the wider search range.
    y = cv.transform(rgb, bond.LUMA[None])
    v = gaussian_filter1d(np.where(valid, np.maximum(1, y), 0).astype("f"), 0.85, axis=1)
    left, centre, right = v[:, :-12], v[:, 6:-6], v[:, 12:]
    a, b = left - centre, right - centre
    usable = (centre >= 120) & (left > 193) & (right > 155) & (a > 14) & (b > 9)
    score = np.sqrt(np.maximum(0, a) * np.maximum(0, b))
    d = OFFSET[6:-6]
    prior = np.where(STATION[:, None] < 10.7, (d + 6) / 12.0, (d + 3) / 22.0)
    peak, gain = contours.peak((usable * score * np.exp(-0.6 * prior**2))[None], float(d[0]))
    return peak[0], gain[0]


def solve(seed, centre, across, samples):
    shift, gain = np.asarray(samples).transpose(1, 0, 2)
    groups = []
    for lo, hi in [(9.18, 10.48), (11.13, 11.44)]:
        i, j = np.where((STATION > lo) & (STATION < hi) & (gain > 24))
        xy = centre[i, j] + across[i, j] * shift[i, j, None]
        groups.append((i, xy))

    def error(projection, k):
        i, xy = groups[k]
        a, b = projection[i, 2 * k], projection[i, 2 * k + 1]
        return ((xy - a) * normal(b - a)).sum(axis=-1)

    # Starting points from independent depth fits along the old aperture
    # bearings. Retain the nearly straight longitudinal edges in 3D.
    prior = np.array(
        [[-209.0, 367.0, 76.0], [-205.0, 314.0, 79.0], [-207.0, 286.0, 84.0], [-204.0, 250.0, 84.0]]
    )

    def residual(z):
        p = z.reshape(-1, 3)
        xy = project(seed, p * 0.001)
        out = [
            ((p - prior) / [1.2, 2.0, 1.4]).ravel(),
            np.diff(p[:, 0]) * 0.25,
            np.diff(p[:, 2]) * 0.25,
        ]
        # Thin the many adjacent samples to balance both tabs and the
        # much sparser end sightings. Use all observations for scoring.
        for k, (i, _) in enumerate(groups):
            out.append(error(xy, k)[~CHECK[i]][:: 110 if k == 0 else 32])
        for k, anchors in enumerate(CORNERS):
            f, u, v = np.asarray(anchors).T
            assert not CHECK[f].any()
            out.append((xy[f, k] - np.column_stack((u, v)) - 0.5).ravel())
        return np.concatenate(out)

    result = least_squares(residual, prior.ravel(), loss="cauchy", f_scale=1.6)
    if not result.success:
        raise ValueError(result.message)
    fitted = result.x.reshape(-1, 3)
    print("Line ends in cabin millimetres\n", fitted.round(3))
    for k, (i, _) in enumerate(groups):
        e = abs(error(project(seed, fitted * 0.001), k))
        for name, mask in (("fit", ~CHECK[i]), ("check", CHECK[i])):
            print(
                "tab",
                k + 1,
                name,
                mask.sum(),
                "distances, p50 p80",
                np.percentile(e[mask], [50, 80]).round(3),
            )


def native_pixels(line, normal, support, lo=8, hi=12.01):
    """Unfiltered image pixels within the projected strip, once each."""
    at = (STATION >= lo) & (STATION <= hi)
    outer, inner = line[at] - 24 * normal[at], line[at] + 44 * normal[at]
    loop = np.rint(np.vstack((outer, inner[::-1])) - 0.5).astype("i")
    x, y, w, h = cv.boundingRect(loop)
    mask = cv.fillPoly(np.zeros((h, w), "u1"), [loop - [x, y]], 1)
    v, u = np.nonzero(mask)
    u, v = u + x, v + y
    valid = (u >= 0) & (u < compare.WIDTH) & (v >= 0) & (v < compare.HEIGHT)
    ids = v[valid] * compare.WIDTH + u[valid]
    return ids[support.ravel()[ids] != 0]


def native(frames, ids, previous):
    # Keep common image addresses, independent of the motion of the rail.
    rgb = np.stack([image.reshape(-1, 3)[ids] for image in frames]).astype("f")
    delta = rgb[1:] - rgb[:1]
    y = delta @ bond.LUMA
    n = np.full(len(y), len(ids))
    count = dy = np.zeros_like(n)
    if previous:
        old_ids, old = previous
        _, a, b = np.intersect1d(ids, old_ids, assume_unique=True, return_indices=True)
        count = np.full_like(n, len(a))
        dy = abs(y[:, a] - old[:, b]).sum(1)
    return (ids, y), np.stack([n, abs(delta).sum((1, 2)) / 3, count, dy], axis=1)


def survey(args):
    seed = np.fromfile(args.track, "<f4").astype(float).reshape(compare.FRAMES, 16)
    centre = project(seed, screen.spline(glaze.lip(args.sections), STATION))
    across = normal(np.gradient(centre, axis=1))
    streams = [compare.film(args.reference, 118), *map(bond.export, args.games)]
    support = [compare.support(k) for k in (135, 0)]
    samples, stats = [], []
    old = live = None
    previous = [None] * len(ZONES)
    pixels = []
    for i, frames in enumerate(zip(*streams, strict=True)):
        xy = (centre[i, :, None, :] + across[i, :, None, :] * OFFSET[:, None] - 0.5).astype("f")
        ok = cv.remap(support[i < 135], xy, None, cv.INTER_NEAREST) != 0
        rgb = [cv.remap(a, xy, None, cv.INTER_LINEAR) for a in frames]
        samples.append(detect(rgb[0], ok))
        if not args.games:
            continue
        # The same projected profiles are used before and after the fit.
        # Weight by projected centreline spacing along this reference rail.
        ds = np.linalg.norm(np.gradient(centre[i], axis=0), axis=-1)
        w = ds[:, None] * ok * (OFFSET >= -24) * (OFFSET < 44)
        delta = np.stack(rgb[1:]).astype("f") - rgb[0]
        y = delta @ bond.LUMA
        if old is None:
            old, live = y, np.zeros_like(w)
        both = w * live
        stats.append(
            np.stack(
                [
                    np.broadcast_to(w.sum(1), y.shape[:2]),
                    (w * abs(delta).mean(-1)).sum(-1),
                    np.broadcast_to(both.sum(1), y.shape[:2]),
                    (both * abs(y - old)).sum(-1),
                ],
                axis=2,
            )
        )
        old, live = y, ok
        scores = []
        for j, (lo, hi) in enumerate(ZONES):
            ids = native_pixels(centre[i], across[i], support[i < 135], lo, hi)
            previous[j], row = native(frames, ids, previous[j])
            scores.append(row)
        pixels.append(scores)

    solve(seed, centre, across, samples)
    if not stats:
        return
    results = np.stack(stats)
    pixels = np.asarray(pixels)
    for name, frames in (
        ("all", FRAME >= 0),
        ("held", CHECK & ~np.isin(FRAME, PROBES)),
        ("near sun", (FRAME >= 864) & (FRAME <= 876)),
    ):
        pairs = frames & np.r_[False, frames[:-1]]
        for j, (lo, hi) in enumerate(ZONES):
            zone = (STATION >= lo) & (STATION < hi)
            n, ae = results[frames][:, :, zone, :2].sum((0, 2)).T
            m, dy = results[pairs][:, :, zone, 2:].sum((0, 2)).T
            nn, error = pixels[frames, j, :, :2].sum(0).T
            mm, change = pixels[pairs, j, :, 2:].sum(0).T
            print(
                name,
                f"{lo:4.1f}..{hi:4.1f}",
                "native pixels",
                int(nn[0]),
                "RGB",
                (error / nn).round(3),
                "temporal Y",
                (change / mm).round(3),
                "profile RGB",
                (ae / n).round(3),
                "temporal Y",
                (dy / m).round(3),
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("games", type=Path, nargs="*")
    parser.add_argument("--sections", type=Path, required=True)
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    cv.setNumThreads(1)
    survey(parser.parse_args())
