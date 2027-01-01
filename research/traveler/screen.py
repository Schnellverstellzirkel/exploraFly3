"""Measure AA-5 glazing, cable and hardware on the recorded cabin poses.

Run from the root with a local pilot movie and a 31 s game export. As in
compare.py, two folders of native f118.png etc. also work. Both images always
use the same pixel coordinates. Repeated samples weight each survey station
equally even where its projection is foreshortened.
"""

import argparse
from pathlib import Path
import re

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

if __package__:
    from . import compare
else:
    import compare


def section(name, path=Path("engine/traveler_sections.inc")):
    text = path.read_text()
    table = text.split("constexpr V3 " + name + "[]{")[1].split("};")[0]
    return np.array([np.fromstring(line, sep=",") for line in re.findall(r"{([^}]+)}", table)])


def station(rows):
    x, y, d = np.asarray(rows, dtype=float).T
    return np.column_stack(((x - 960) * d / 1575, d, (540 - y) * d / 1575))


# Keep identical support for the wire before and after the bend fit.
def wire():
    knots = [
        [618, 360, .490], [690, 329, .510], [771, 308, .527], [837, 273, .538],
        [894, 263, .540], [957, 240, .548], [999, 228, .550], [1067, 195, .550],
        [1133, 158, .552], [1229, 100, .556],
    ]
    curve = station(knots)
    rake = np.clip((980 - np.array(knots)[:, 0]) / 840, 0, 1)
    return curve / (1 - .004467205 - .006309264 * rake[:, None])


def spline(p, t):
    i = np.clip(t.astype(int), 0, len(p) - 2)
    a, b = p[np.maximum(i - 1, 0)], p[i]
    c, d = p[i + 1], p[np.minimum(i + 2, len(p) - 1)]
    s = (t - i)[:, None]
    k = (2 * a - 5 * b + 4 * c - d) + (3 * (b - c) - a + d) * s
    return b + .5 * s * (c - a + k * s)


def curves():
    side, seal = section("side"), section("seal")
    for p, stations, limits, regions in [
        (side, np.arange(1.2, 11., .021), (1.2, 11.), {"ground": (-315, -30, 3)}),
        (side, np.arange(3, 12, .015), (3.2, 6.4), {"lower": (-125, -20)}),
        (side, np.arange(3, 12, .015), (6.4, 11.2),
         {"upper": (-125, -22), "retainer": (-10, 12), "land": (16, 38)}),
        (seal, np.arange(5, 15, .013), (6.8, 9.5),
         {"gasket": (-20, -2), "bond": (3, 25), "sky": (43, 100)}),
        (wire(), np.arange(2.2, 8.85, .012), (2.2, 8.85), {"leads": (-4, 6)}),
    ]:
        t = stations[(stations >= limits[0]) & (stations < limits[1])]
        yield np.stack([spline(p, t + o) for o in (-.002, 0., .002)]), regions


def regions(row, profiles):
    shift = row[9:12]
    rotation = Rotation.from_rotvec(row[6:9]).as_matrix()

    def project(p):
        q = p[..., [0, 2, 1]] * [1, -1, 1] @ rotation.T + shift
        return [960, 540] + 1575 * q[..., :2] / q[..., 2:]

    for points, limits in profiles:
        a, b, c = project(points)
        v = c - a
        n = v[:, ::-1] * [-1, 1] / np.linalg.norm(v, axis=1)[:, None]
        for name, offsets in limits.items():
            xy = b[:, None] + np.arange(*offsets)[:, None] * n[:, None]
            if name == "ground":
                # Select rays below the horizon from the camera attitude.
                # This test is independent of the colours in either image.
                elevation, bank = row[4:6]
                x, y = (xy - [960, 540]).reshape(-1, 2).T / 1575
                up = np.sin(elevation) - np.cos(elevation) * (x * np.sin(bank) + y * np.cos(bank))
                xy = xy.reshape(-1, 2)[up < -.01]
            yield name, xy

    # Reuse the survey bearings from Mesh::compass and header.py.
    tl, bl = station([[1678, 78, .683], [1711, 283, .675]])
    edge = project(tl + np.arange(.17, .95, .005)[:, None] * (bl - tl))
    yield "compass", edge[:, None] + np.arange(-7, 5)[:, None] * [1, 0]
    studs = station([[238.6, 99.4, .365], [832, 126, .516],
                     [1029, 52, .526], [1229.5, -4.8, .540]])
    tile = np.mgrid[-24:25, -23:24].reshape(2, -1).T
    yield "studs", project(studs)[:, None] + tile


def measure(frames, reference, game):
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(-1, 16).astype(float)
    profiles = list(curves())
    errors = {}
    counts = {}
    for i, a, b in zip(frames, reference, game, strict=True):
        support = compare.support(i)
        for key, xy in regions(poses[i], profiles):
            x, y = np.floor(xy).astype(int).reshape(-1, 2).T
            valid = (x >= 0) & (x < compare.WIDTH) & (y >= 0) & (y < compare.HEIGHT)
            x, y = x[valid], y[valid]
            valid = support[y, x] != 0
            x, y = x[valid], y[valid]
            if not len(x):
                continue
            errors[key] = errors.get(key, 0) + cv.absdiff(a[y, x], b[y, x]).sum()
            counts[key] = counts.get(key, 0) + len(x)
    for key in counts:
        print(f"  {key:10s} {counts[key]:10d} samples   RGB MAE {errors[key]/(3*counts[key]):6.2f}")


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path)
    args = parser.parse_args()
    if args.game.is_dir():
        for name, times in (("Fit", compare.FIT), ("Check", compare.CHECK)):
            print(name)
            measure([(t - 118) * 30 for t in times], compare.stills(args.reference, times),
                    compare.stills(args.game, times))
    else:
        measure(range(compare.FRAMES), compare.film(args.reference, 118), compare.film(args.game, 0))
