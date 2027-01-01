"""Low cover on Norwegian benches. Run from the repository root, see sedge.md."""

import argparse
from pathlib import Path

import numpy as np
import outcrop
from heath_sites import SITES, STEP, WINDOW, cover, distance, survey
from scipy import ndimage as ndi


def bench(site):
    raw = survey(site, "DTM")
    height = distance(raw, survey(site, "DOM"))
    z = raw[WINDOW][STEP]
    taps = [0.125, 0.75, 0.125]
    north, east = np.gradient(ndi.convolve1d(ndi.convolve1d(z, taps, 0), taps, 1), 2.5)
    up = 1.0 / np.sqrt(1.0 + north**2 + east**2)
    green, snow = cover(site)
    # Exclude the taller layer in a 3.5 m neighbourhood. Both surveys
    # still include small stones and differences between interpolations.
    low = ndi.maximum_filter(height, 7)[STEP] <= 0.60
    soil = (green > 0.67) & (snow < 0.09) & (z > 825.0) & (z < 1380.0)
    selected = height[STEP][low & soil & (up > 0.81) & (up <= 0.94)]
    print(site[1], len(selected), np.round(np.percentile(selected, [50, 90]), 3))


def hollows(path):
    import cv2 as cv
    from scipy.spatial import cKDTree

    image = cv.imread(str(path))
    if image is None or image.shape[:2] != (3168, 4752):
        raise ValueError("Expected the original 4752 × 3168 Geiranger photograph")
    crop = image[1576:1920, 3040:3604].astype("f")
    b, g, r = np.moveaxis(crop, -1, 0)
    green = (g > 0.99 * r) & (g > 1.10 * b)
    inside = cv.erode(green.astype("u1"), np.ones((7, 7), "u1")).astype(bool)
    y = cv.transform(crop, np.array([[0.0722, 0.7152, 0.2126]], "f"))
    mean = cv.GaussianBlur(y, (0, 0), 10.0)
    band = (cv.GaussianBlur(y, (0, 0), 1.6) - mean) / np.maximum(mean, 20.0)
    blobs = cv.connectedComponentsWithStats(((band < -0.12) & inside).astype("u1"))[2][1:]
    blobs = blobs[(blobs[:, 4] >= 10) & (blobs[:, 4] < 500)]
    trough = band == cv.erode(band, np.ones((13, 13), "u1"))
    points = np.column_stack(np.where(trough & (band < -0.175) & inside))
    nearest = cKDTree(points).query(points, k=2)[0][:, 1]
    print("Median hollow bounds in pixels", np.median(blobs[:, 2:4], axis=0))
    print("Local minima", len(points), "median separation in pixels", np.median(nearest))
    print("Relative contrast", np.round(band[inside].std(), 4))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=outcrop.root)
    parser.add_argument("--photo", type=Path)
    args = parser.parse_args()
    outcrop.root = args.cache
    outcrop.root.mkdir(parents=True, exist_ok=True)
    print("Adapted from Kartverket under CC BY 4.0")
    print("Site count [median p90] in metres")
    for location in SITES:
        bench(location)
    if args.photo:
        hollows(args.photo)
