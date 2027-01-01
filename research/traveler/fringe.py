"""Check cloth crossings, the solid trim and the moving solar return on the stud."""

import argparse
import subprocess
from io import BytesIO
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import brow, compare

ALONG = np.arange(0.10, 0.66, 0.002)
ACROSS = np.arange(-8, 15)
HELD = np.arange(compare.FRAMES) // 30 % 3 == 1
# Centre of the original stud and an adjacent point defining the cabin x axis.
PIN = np.array([-0.04618, 1.00589, -0.30813])


def cuts(probe):
    rows = np.loadtxt(BytesIO(subprocess.check_output([probe])))
    for side in (0, 1):
        u, _, *xyz = rows[rows[:, 1] == side].T
        if not len(u) or np.any(np.diff(u) <= 0):
            raise ValueError("Expected ordered mat stations on both edges")
        points = np.column_stack([np.interp(ALONG, u, x) for x in xyz])
        xy, normal = brow.project(points)
        yield xy, normal * (1 - 2 * side)


def acquire(path, start, edges):
    pin = brow.project(np.stack([PIN, PIN + [0.001, 0, 0]]))[0][:, 0]
    profile = np.empty((2, compare.FRAMES, len(ALONG), len(ACROSS)), "f")
    peak = np.full(compare.FRAMES, np.nan)
    masks = [compare.support(135), compare.support(0)]
    # A glint moves as well as changing in brightness. Search a small area
    # around the physical pin for a compact bright centre in a dark ring.
    y, x = np.mgrid[-11:12, -17:18]
    weight = np.exp(-0.5 * ((x / 8.0) ** 2 + (y / 2.65) ** 2))
    weight[(abs(x) > 12) | (abs(y) > 6)] = 0
    for i, frame in enumerate(compare.film(path, start)):

        def sample(coords, frame=frame, mask=masks[i < 135]):
            xy = np.float32(coords)
            image = cv.remap(frame, xy, None, cv.INTER_LINEAR)
            valid = cv.remap(mask, xy, None, cv.INTER_LINEAR)
            luma = image.astype("f") @ np.float32([0.0722, 0.7152, 0.2126])
            luma[valid < 255] = np.nan
            return luma

        for side, (xy, normal) in enumerate(edges):
            row = xy[i, :, None] + normal[i, :, None] * ACROSS[:, None]
            profile[side, i] = sample(row)
        patch = sample(pin[i] + np.stack((x, y), -1))
        if np.isfinite(patch).all():
            centre = cv.GaussianBlur(patch, (0, 0), 0.83)
            ring = cv.GaussianBlur(patch, (0, 0), 2.9)
            peak[i] = patch.flat[np.argmax(weight * (centre - ring))]
    return profile, peak


def crossing(row, code):
    # Nearest rising crossing, interpolated in linear code values.
    hits = (row[..., :-1] < code) & (row[..., 1:] >= code)
    score = np.where(hits, abs(ACROSS[:-1] - 0.5), 99.0)
    k = score.argmin(-1)

    def at(offset):
        j = np.clip(k + offset, 0, len(ACROSS) - 1)
        return np.take_along_axis(row, j[..., None], -1)[..., 0]

    good = (score.min(-1) < 8) & (at(-1) < code + 7) & (at(2) > code - 7)
    fraction = (code - at(0)) / np.maximum(0.05, at(1) - at(0))
    return np.where(good, ACROSS[k] + fraction, np.nan)


def measure(data, edges):
    curves = [
        ("seal", 0, 66, 86, 112),
        ("binding", 1, 66, 86, 112),
        ("metal", 0, -185, -145, -91),
    ]
    for name, side, low, centre, high in curves:
        xy, direction = edges[side]
        delta = np.diff(xy, axis=0, prepend=xy[:1])
        speed = abs((direction * delta).sum(-1))
        peaks, widths = [], []
        for profile, _ in data:
            row = profile[side] * np.sign(centre)
            left, mid, right = (crossing(row, c) for c in (low, centre, high))
            span = right - left
            valid = (left <= mid) & (mid <= right) & (span > 0.1) & (span < 7)
            widths.append(np.where(valid, span, np.nan))
            peaks.append(mid)
        width, peak = np.stack(widths), np.stack(peaks)
        for label, rows in [("fit", ~HELD), ("held", HELD)]:
            common = rows[:, None] & np.isfinite(peak).all(0)
            shift = abs(peak[:, common] - peak[0, common])
            print(
                name,
                label,
                "position n",
                common.sum(),
                "median absolute px",
                np.median(shift, axis=1).round(2),
            )
            common = rows[:, None] & np.isfinite(width).all(0)
            for group, select in [("slow", speed < 1.5), ("fast", speed >= 5)]:
                use = common & select
                if use.any():
                    print(
                        name,
                        label,
                        group,
                        "n",
                        use.sum(),
                        "median width px",
                        np.median(width[:, use], axis=1).round(2),
                    )
    peak = np.stack([value for _, value in data])
    for label, rows in [("fit", ~HELD), ("held", HELD)]:
        valid = rows & np.isfinite(peak).all(0)
        y = peak[:, valid]
        print(
            "pin",
            label,
            "n",
            valid.sum(),
            "peak MAE",
            abs(y - y[0]).mean(1).round(2),
            "correlation",
            np.corrcoef(y)[0].round(3),
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("rendered", type=Path, nargs="+")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-fringe"))
    args = parser.parse_args()
    cv.setNumThreads(1)
    edges = list(cuts(args.probe))
    data = [acquire(args.reference, 118, edges)]
    data.extend(acquire(path, 0, edges) for path in args.rendered)
    print("Columns", args.reference, *args.rendered)
    measure(data, edges)


if __name__ == "__main__":
    main()
