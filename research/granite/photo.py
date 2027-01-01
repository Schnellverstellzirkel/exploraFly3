"""Estimate picture scale using the Oldedalen skyline fit in README.md.

Run from the root with a local copy of the full 6497 x 2983 Hoven image
and the heights used in research/geology. Reports display contrast in
the same bands as research/uplands/bands.py. No reference pixels shipped.
"""

import runpy
import sys

import cv2
import numpy as np
from scipy import ndimage


FOCAL = 15082.19
PITCH = 3.87
PATCHES = [(958, 962, 514, 296), (2455, 853, 492, 312), (3630, 811, 453, 178)]


def distances(dtm, x, y, width, height):
    # First return along rays from Hoven. Include effective curvature
    # for the far skyline. Angles and horizon slope use a local fit.
    dx = x + np.arange(.5, width, 4.) - 3248.5
    dy = y + np.arange(.5, height, 4.) - 1491.5
    angle = np.radians(186.589) + np.arctan(dx / FOCAL)
    length = np.arange(100., 38500., 8.)
    east = 2725.094 + np.sin(angle[:, None])*length*.1
    north = 3876.687 + np.cos(angle[:, None])*length*.1
    z = ndimage.map_coordinates(dtm, [north, east], order=1, mode="constant", cval=-500.)
    horizon = (z - 997. - length**2 / 1.484e7) / length
    pitch = np.tan(np.radians(-2.87053))
    h = (horizon - pitch) * np.hypot(FOCAL, dx[:, None]) + .00913*dx[:, None]
    ranges = []
    for line in h:
        hit = np.searchsorted(np.maximum.accumulate(line), -dy)
        ranges.extend(length[hit[hit < len(length)]])
    return np.percentile(ranges, [10, 50, 90])


if __name__ == "__main__":
    cv2.setNumThreads(1)
    photo = cv2.imread(sys.argv[1])
    if photo is None or photo.shape[:2] != (2983, 6497):
        raise SystemExit("Pass the full 6497 x 2983 Hoven photo")
    field = np.memmap(".cache/geology/olden-h.f32", np.float32, "r", shape=(4096, 4096))
    spatial = runpy.run_path("research/uplands/bands.py")["spatial"]
    print("crop, distance in metres (10%, 50%, 90%), size, RMS1 RMS2 RMS4")
    for patch in PATCHES:
        x, y, w, h = patch
        distance = distances(field, *patch)
        factor = distance[1] / FOCAL / PITCH
        size = round(w * factor), round(h * factor)
        crop = photo[y:y+h, x:x+w]
        matched = cv2.resize(crop, size, interpolation=cv2.INTER_AREA)
        print(patch, distance.round(), size, spatial(matched, np.s_[:, :])[4:7].round(2))
