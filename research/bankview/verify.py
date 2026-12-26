"""Measure reference landmarks against native Vulkan D32 readback in screen space."""
import argparse
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree

from align import NOMINAL, directions
from marks import SHOULDER, RIDGE, MIDDLE, UPPER, LOWER, SKYLINE


def screen_distances(mask, points):
    # Both orientations of depth discontinuity. A boundary between pixels
    # (x,y) and (x+1,y) lies at (x+1,y+.5) in the engine's convention.
    j, i = np.nonzero(mask[:-1] != mask[1:])
    y, x = np.nonzero(mask[:, :-1] != mask[:, 1:])
    edge = np.vstack((np.c_[i + .5, j + 1], np.c_[x + 1, y + .5]))
    if len(edge) == 0:
        raise ValueError("No matching edge in this frame")
    return cKDTree(edge).query(points)[0]


def terrain_hits(path, q=NOMINAL):
    depth = np.fromfile(path, dtype="<f4").reshape((1280, 719))
    if not np.all(np.isfinite(depth) & (depth >= 0) & (depth <= 1)):
        raise ValueError("Invalid depth")
    y, x = np.ogrid[0:1280, 0:719]
    dx, dy, dz = directions(q, x + .5, y + .5)
    # Reverse Z. Distinguish horizontal radial distance from camera-forward depth.
    scale = .1 / np.maximum(depth.astype(float), 1e-8) / q[6]
    east, north = q[0] + dx*scale, q[1] + dy*scale
    distance = np.hypot(dx, dy) * scale
    altitude = q[2] + dz*scale + (distance**2)/12742000.
    return depth, east, north, altitude, distance


def verify(path, q=NOMINAL):
    depth, east, north, altitude, distance = terrain_hits(path, q)
    basin = (abs(east - 422750) < 600) & (abs(north - 6889780) < 550)
    errors = {
        "Shoulder": screen_distances(distance < 1050, SHOULDER),
        "Ridge A": screen_distances(distance < 2100, RIDGE[RIDGE[:, 0] < 538]),
        "Ridge B": screen_distances(distance < 2710, RIDGE[RIDGE[:, 0] >= 538]),
        "Middle": screen_distances(distance < 9000, MIDDLE),
        "Upper lake": screen_distances(basin & (abs(altitude - 1298.3125) < .15), UPPER),
        "Lower lake": screen_distances(basin & (abs(altitude - 1296) < .15), LOWER),
        "Skyline": screen_distances(depth > 0, SKYLINE),
    }
    print(path)
    for name, values in errors.items():
        stats = np.percentile(values, [50, 90, 100])
        print("%-12s %2d points, median %.2f, p90 %.2f, max %.2f" % (name, len(values), *stats))
    return errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("readbacks", type=Path, nargs="+")
    args = parser.parse_args()
    for readback in args.readbacks:
        verify(readback)
