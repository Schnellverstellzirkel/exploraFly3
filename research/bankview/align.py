"""Measure terrain alignment with a centred, square-pixel, pinhole camera.

The photograph is never needed by this stage. Projection follows engine/space.hpp.
X and Y are ETRS89 / UTM 32 metres. Z is survey altitude, prior to the 2.5 m shift.
"""
import argparse
import ctypes
from math import atan, cos, degrees, radians, sin
from time import perf_counter
import numpy as np
from scipy import ndimage, optimize, spatial

from horizon import CACHE, distant
from marks import SHOULDER, RIDGE, MIDDLE, UPPER, LOWER, SKYLINE


ORIGIN = np.array([420440., 6895000., 2.5])
# Preserved camera used in the published measurements. Parameters are retained
# to sub-pixel reproduction precision, not a claim about physical accuracy.
NOMINAL = np.array([424966.326536, 6887654.157971, 2004.583704,
                    311.468782, -3.329045, 23.106735, 566.119011])
INITIAL = np.array([424972.683, 6887655.368, 2000.073,
                    311.55031, -3.24511, 22.88279, 574.69906])
MAP_SEED = np.array([425079, 6887628, 2000, 310, -3, 24, 580.])
LABELS = ("Shoulder", "Ridge", "Middle", "Lakes", "Skyline")
WEIGHTS = np.array([3., 3., 3., 3., 7.])


def command(q):
    return " ".join("%.8f" % a for a in [*(q[:3] - ORIGIN), *q[3:6], degrees(2*atan(640/q[6]))])


def axes(h, e, b):
    h, e, b = map(radians, (h, e, b))
    right = np.array([cos(h), -sin(h), 0])
    forward = np.array([sin(h)*cos(e), cos(h)*cos(e), sin(e)])
    right = right*cos(b) - np.cross(right, forward)*sin(b)
    return np.column_stack((right, forward, np.cross(right, forward)))


def directions(q, x, y):
    """Unnormalised world vectors with axial depth f, including every pixel centre."""
    h, e, b = map(radians, q[3:6])
    x, y = x - 359.5, 640 - y
    a, v = x*cos(b) + y*sin(b), -x*sin(b) + y*cos(b)
    c = q[6]*cos(e) - v*sin(e)
    return cos(h)*a + sin(h)*c, -sin(h)*a + cos(h)*c, q[6]*sin(e) + v*cos(e)


def project(q, points):
    d = points - q[:3]
    d[:, 2] -= (d[:, 0]**2 + d[:, 1]**2)/12742000.
    x, y, z = (d @ axes(*q[3:6])).T
    return np.column_stack((359.5 + q[6]*x/y, 640 - q[6]*z/y))


class Grid:
    """Horizontal DDA traversal of a bilinear field with north-positive rows."""

    def __init__(self, base, pitch, data):
        if data.ndim != 2 or data.shape[0] != data.shape[1] or data.shape[0] < 2:
            raise ValueError("Expected square height grid")
        self.base, self.pitch = np.array(base), pitch
        self.field = np.ascontiguousarray(data, dtype=np.float32)
        lib = ctypes.CDLL("./build-bankview/ridge.so")
        self.profile = lib.bank_profile
        row = np.ctypeslib.ndpointer(np.float64, 1, flags="C_CONTIGUOUS")
        matrix = np.ctypeslib.ndpointer(np.float64, 2, flags="C_CONTIGUOUS")
        raster = np.ctypeslib.ndpointer(np.float32, 2, flags="C_CONTIGUOUS")
        self.profile.argtypes = [raster, ctypes.c_int, ctypes.c_double,
                                 row, matrix, matrix, ctypes.c_int]
        self.profile.restype = None

    def trace(self, position, rays):
        eye = np.r_[(position[:2] - self.base)/self.pitch, position[2]]
        if rays.ndim != 2 or rays.shape[1] != 4:
            raise ValueError("Expected n × 4 bearing and interval matrix")
        result = np.empty((len(rays), 2), float)
        self.profile(self.field, len(self.field), self.pitch, eye,
                     np.ascontiguousarray(rays, dtype=np.float64), result, len(rays))
        return result

    def residual(self, q, markers, near, far):
        u, v, w = directions(q, *markers.T)
        distance = np.hypot(u, v)
        rays = np.column_stack((u/distance, v/distance, np.broadcast_to(near, u.shape),
                                np.broadcast_to(far, u.shape)))
        slope, _ = self.trace(q[:3], rays).T
        # Angular error in equivalent pixel units on a vertical through the
        # observed bearing. Independent screen-space distances come from verify.py.
        return slope * distance - w


def shoreline(heights, level):
    # Find the largest connected, nearly level water surface in this small basin.
    crop = heights[1400:1650, 2150:2450]
    labels, _ = ndimage.label(abs(crop - level) < .12)
    lake = labels == (1 + np.bincount(labels.ravel())[1:].argmax())
    j, i = np.nonzero(lake & ~ndimage.binary_erosion(lake))
    return np.column_stack((399960 + 10*(i + 2150), 6874520 + 10*(j + 1400),
                            np.full(len(i), level)))


class Survey:
    def __init__(self):
        raw = np.fromfile(CACHE / "taf.r16", dtype="<u2").reshape(4096, 4096)
        heights = raw.astype("f")*.0625 - 125.5
        self.local = Grid((399960, 6874520), 10, heights)
        self.far = Grid((346420, 6874020), 40, distant())
        self.lakes = [(shoreline(heights, h), points)
                      for h, points in [(1298.3125, UPPER), (1296., LOWER)]]

    def residuals(self, q):
        water = [spatial.cKDTree(project(q, land)).query(uv)[0] for land, uv in self.lakes]
        return (self.local.residual(q, SHOULDER, 40, 1050),
                self.local.residual(q, RIDGE, 40, np.where(RIDGE[:, 0] < 538, 2100, 2710)),
                self.local.residual(q, MIDDLE, 4100, 9000), np.concatenate(water),
                self.far.residual(q, SKYLINE, 9500, 80000))

    def fit(self, start, weights=WEIGHTS):
        start = np.asarray(start, dtype=float)

        def evaluate(delta):
            groups = self.residuals(start + delta)
            return np.concatenate([r/w for r, w in zip(groups, weights)])

        # Optimise offsets to avoid large, easting-dependent finite-difference steps.
        result = optimize.least_squares(evaluate, np.zeros(7), x_scale=[100, 100, 100, 3, 3, 3, 150],
                                        loss="soft_l1", max_nfev=64)
        return start + result.x, result.cost, result.nfev

    def report(self, q):
        print("Camera", command(q))
        for name, group in zip(LABELS, self.residuals(q)):
            med, p90 = np.percentile(abs(group), [50, 90])
            print("%-10s %2d points, median %.2f, p90 %.2f" % (name, len(group), med, p90))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stress", action="store_true", help="run alternative starts and omit groups")
    parser.add_argument("--arguments", action="store_true", help="print frozen pose for the game")
    args = parser.parse_args()
    if args.arguments:
        print(command(NOMINAL))
        return
    survey = Survey()
    survey.report(NOMINAL)
    tests = [("Local", INITIAL, WEIGHTS), ("Map", MAP_SEED, WEIGHTS)]
    if args.stress:
        tests.append(("Earlier", [425067, 6887511, 2016, 311.88, -3.23, 22.08, 619.3], WEIGHTS))
        tests.append(("Sky weight", NOMINAL, [3, 3, 3, 3, 4]))
        for i, label in enumerate(LABELS):
            weights = WEIGHTS.copy()
            weights[i] = np.inf
            tests.append(("Without " + label, NOMINAL, weights))
    for label, seed, weights in tests:
        start = perf_counter()
        q, cost, steps = survey.fit(seed, weights)
        print("%-17s %2d steps, %.3f s, cost %.3f" %
              (label, steps, perf_counter() - start, cost), command(q))
        if label.startswith("Without "):
            group = survey.residuals(q)[LABELS.index(label[8:])]
            print("  Withheld median and p90", np.round(np.percentile(abs(group), [50, 90]), 2))


if __name__ == "__main__":
    main()
