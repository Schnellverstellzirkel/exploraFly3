"""Cross-check surveyed paint widths and end points against ground-classified laser swaths."""

import argparse
from pathlib import Path

import grade
import laspy
import numpy as np
from kerdata import across, along, start
from markings import cross_strip, main_strip
from scipy.optimize import least_squares
from scipy.special import ndtr
from scipy.stats import binned_statistic


def strip_returns(d, region):
    for name in sorted(d.glob("*.laz")):
        with laspy.open(name) as src:
            p = np.stack([region.origin, region.end])
            axes = start + p[:, 0:1] * across + p[:, 1:2] * along
            if np.any(axes.min(0) - 35 > src.header.maxs[:2]) or np.any(
                axes.max(0) + 35 < src.header.mins[:2]
            ):
                continue
            for pts in src.chunk_iterator(1000000):
                dx, dy = pts.x - start[0], pts.y - start[1]
                x, y = region.local(dx * across[0] + dy * across[1], dx * along[0] + dy * along[1])
                mask = (
                    (np.abs(x) < region.half + 2.0)
                    & (y > -6.0)
                    & (y < region.length + 6.0)
                    & (pts.withheld == 0)
                    & (pts.classification == 2)
                )
                if np.any(mask):
                    yield np.column_stack(
                        (x[mask], y[mask], pts.intensity[mask], pts.point_source_id[mask])
                    )


def fit(x, values, mid, width, reach):
    """Two steps observed through a footprint with unknown radiometric gain and blur."""
    select = np.abs(x - mid) < width * 0.5 + reach
    x = x[select] - mid
    y = values[select]
    if len(x) < 20:
        raise ValueError(f"Only {len(x)} pulses")
    y = y / max(17000.0, np.median(y[abs(x) < 0.25 * width]))
    ref = np.median(y[abs(x) >= 0.5 * width + 0.54 * reach])

    def model(params):
        c, w, base, dy, sigma = params
        return base + dy * (ndtr((x - c + 0.5 * w) / sigma) - ndtr((x - c - 0.5 * w) / sigma)) - y

    lo = [-reach, 0.15, 0.035, 0.23, 0.055]
    hi = [reach, width + 2 * reach, 1.0, 2.0, 0.92]
    result = least_squares(
        model,
        [0.0, width, np.clip(ref, 0.04, 0.6), 0.85, 0.24],
        bounds=(lo, hi),
        loss="soft_l1",
        f_scale=0.1,
    )
    return mid + result.x[0], result.x[1]


def audit(points, layout):
    x, y, signal, source = points.T
    # Return intensity depends on the scan and pavement. Estimate its
    # local gain on two parallel dark strips next to the centreline.
    raw = signal
    signal = signal.copy()
    bins = np.arange(-42, layout.length + 48, 6.0)
    distance = abs(x - layout.offset - y * layout.slope)
    for number in np.unique(source):
        scan = source == number
        near = scan & (distance > 1.65) & (distance < 4.0)
        if near.sum() < 10:
            continue
        median = binned_statistic(y[near], raw[near], statistic="median", bins=bins)[0]
        ok = np.isfinite(median) & (median > 0.0)
        if ok.any():
            bg = np.interp(y[scan], bins[:-1][ok] + 3, median[ok])
            signal[scan] = raw[scan] * 8200.0 / bg
    stripes = []
    for a, b, l, r, u, v in layout.spans().astype(float):
        if b - a < 23.0 or r - l < 0.65:
            continue
        mid = 0.5 * (a + b)
        center = 0.25 * (l + r + u + v)
        core = (a + 2.0 < y) & (y < b - 2.0)
        s = signal if r - l < 1.1 else raw
        xc, w = fit(x[core], s[core], center, r - l, min(1.42, 0.78 * (r - l) + 0.51))
        inner = abs(x - xc) < 0.29 * (r - l)
        yc, h = fit(y[inner], s[inner], mid, b - a, 7.0 if r - l < 1.1 else 3.8)
        stripes.append((mid, center, r - l, xc, w, yc - h * 0.5 - a, yc + h * 0.5 - b))

    d = np.array(stripes)
    axis = d[np.abs(d[:, 1]) < 1.2]
    print(
        "centreline count",
        len(axis),
        "offset, slope",
        np.polyfit(axis[:, 0], axis[:, 3], 1)[::-1].round(6),
    )
    for label, low, high in [("dashes", 0.65, 1.1), ("bars", 1.1, 2.0), ("blocks", 5.0, 7.0)]:
        g = d[(d[:, 2] >= low) & (d[:, 2] < high)]
        if len(g):
            print(
                label,
                len(g),
                "width p10/50/90 m",
                np.percentile(g[:, 4], [10, 50, 90]).round(3),
                "median absolute cross/along m",
                round(np.median(abs(g[:, 3] - g[:, 1])), 3),
                round(np.median(abs(g[:, 5:])), 3),
            )
            if label == "blocks":
                print("block centres", g[:, 3].round(3))
    return d


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tiles", type=Path)
    opt = parser.parse_args()
    for strip, marks in zip(grade.strips, [main_strip(), cross_strip()], strict=True):
        pulses = np.concatenate(list(strip_returns(opt.tiles, strip)))
        print(round(strip.length), "m, ground pulses", len(pulses))
        audit(pulses, marks)
