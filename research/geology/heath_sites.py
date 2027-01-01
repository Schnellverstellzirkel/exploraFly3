"""Compare simulated heath with terrain-normal separations of two Kartverket returns.

Run from repository root. See heath.md for interpretation, licence and dependencies.
"""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import outcrop
from scipy import ndimage as ndi

SITES = (
    ("olden", "knee", 6840, 13260),
    ("fjord", "massif", 4360, -15040),
    ("olden", "overlook", -5600, 1770),
    ("olden", "strand", -6730, 500),
)
WINDOW = np.s_[24:2024, 24:2024]
STEP = np.s_[::5, ::5]


def survey(site, layer):
    region, label, cx, cy = site
    ox, oy, e, _ = outcrop.sites[region]
    outcrop.service = f"https://hoydedata.no/arcgis/rest/services/{layer}/ImageServer/exportImage"
    return outcrop.read(
        f"loc_{label}_{layer}_1024_50", ox + cx - 512, oy + cy - 512, e, 1024, 1024, 0.5
    )


def distance(raw, dom):
    """Minimum distance to a ground column, censored at 4.5 m."""
    sample = dom[WINDOW]
    result = np.clip(sample - raw[WINDOW], 0, 4.5) ** 2
    for v in range(-9, 10):
        for u in range(-9, 10):
            if u * u + v * v >= 81 or (u == 0 and v == 0):
                continue
            z = raw[24 + v : 2024 + v, 24 + u : 2024 + u]
            dz = np.maximum(0.0, sample - z)
            np.minimum(result, 0.25 * (u * u + v * v) + dz * dz, out=result)
    return np.sqrt(result)


def cover(site):
    region, _, cx, cy = site
    # Match the order of the field's channel packing and texel centres.
    with_path = "assets/" + region + ".veg"
    encoded = np.frombuffer(
        subprocess.check_output(["zstd", "-qdc", with_path]), dtype="<u2"
    ).reshape((4096, 4096))
    positions = np.mgrid[-200:200, -200:200].astype("f") * 2.5
    i, j = ((positions[0] + cy) * 0.1 + 2047.5), (positions[1] + cx) * 0.1 + 2047.5
    c, r = int(i[0, 0]), int(j[0, 0])
    a = encoded[c : c + 103, r : r + 103]
    return [
        ndi.map_coordinates(((a >> k) & 15).astype("f") / 15, [i - c, j - r], order=1)
        for k in (4, 8)
    ]


def observe(site):
    dtm = survey(site, "DTM")
    h = distance(dtm, survey(site, "DOM"))
    heights = dtm[WINDOW][STEP]
    green, snow = cover(site)
    p = [0.125, 0.75, 0.125]
    z = ndi.convolve1d(ndi.convolve1d(heights, p, 0), p, 1)
    north, east = np.gradient(z, 2.5)
    nz = 1.0 / np.sqrt(1.0 + east * east + north * north)
    peak = ndi.maximum_filter(h, 7)[STEP]
    mask = (
        (heights > 610)
        & (heights < 1300)
        & (snow < 0.10)
        & (peak < 2.5)
        & (nz >= 0.61)
        & (nz < 0.84)
        & (green > 0.73)
    )
    xy = np.mgrid[0:2000:5, 0:2000:5][:, mask]
    v = h[tuple(xy)]
    if not v.size:
        raise ValueError(f"No valid samples at {site[1]}")
    # Rows increase north. Project the uphill tangent back to the horizontal plane.
    north, east = np.gradient(heights.astype(float), 2.5)
    n = np.hypot(north, east).clip(0.01)
    across = np.array([east, -north]) / n
    along = np.array([north, east]) / (n * np.sqrt(1 + n * n))

    def lag(direction, t):
        rc = xy + direction[:, mask] * 2.0 * t
        other = ndi.map_coordinates(h, rc, order=1, mode="nearest")
        # Tall objects outside the selection are a separate population.
        return np.sqrt(np.mean(np.minimum(other - v, 1.5) ** 2) * 0.5)

    stats = [
        *np.percentile(v, [25, 50, 75, 90]),
        *(lag(k, t) for t in (1.0, 3.0) for k in (across, along)),
    ]
    print(site[1], v.size, *np.round(stats, 3))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=outcrop.root)
    args = parser.parse_args()
    outcrop.root = args.cache
    outcrop.root.mkdir(parents=True, exist_ok=True)
    print("Adapted from Kartverket under CC BY 4.0")
    print("site count p25 p50 p75 p90 across1 up1 across3 up3 (m)")
    for site in SITES:
        observe(site)


if __name__ == "__main__":
    main()
