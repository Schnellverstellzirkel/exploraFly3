"""Measure controls held out from the A.P. 4272C Fig. 2 instrument fit."""
import argparse
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cockpitmatch"))
from project import axes, fit, PHOTO, read_model


# Manually located landmarks from the 1953 Fig. 2 spread in full scan
# coordinates. The button and hinge are less distinct than the bars.
names = ("button", "flange", "hinge", "port toe bar", "starboard toe bar")
pixels = np.array([[542, 405], [581, 545], [567, 624], [442, 618], [709, 614]], dtype=float)

# Current neutral coordinates in body metres. Use the same landmarks in
# all 15 camera and crop hypotheses. Do not fit these points.
grip = np.array([0., .145, 1.097])
column = grip + np.array([[-.021, -.019, .064], [.006, 0., -.052], [0., 0., -.201]])
bar = np.array([.011, .037])
ca, sa = np.cos(.34), np.sin(.34)
foot = np.array([.552, .461]) + np.array([[ca, sa], [-sa, ca]]) @ bar
points = np.vstack([column, [-.130, *foot], [.130, *foot]])
old = points - np.array([[0, 0, .040]] * 3 + [[0, 0, .050]] * 2)


def residual(q, principal, pose):
    camera = (q - pose[:3]) @ axes(pose)
    assert np.all(camera[:, 2] > 0)
    return principal + pose[6] * camera[:, :2] / camera[:, 2:] - pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", help="CSV output of controls-gauges")
    args = parser.parse_args()
    mesh, rows, reference, eye = read_model(args.model)
    include = np.array([r["group"] == "centre" for r in rows])
    assert include.sum() == 6
    base = (PHOTO[:2] + PHOTO[2:]) * .5
    errors = []
    for location in [eye, eye + [0, -.27, .15], eye + [0, -.1, .30]]:
        for dx, dy in [(0, 0), (0, 80), (0, -80), (80, 0), (-80, 0)]:
            principal = base + [dx, dy]
            pose = fit(mesh, principal, reference, include, location)
            errors.append(np.stack([residual(q, principal, pose) for q in (old, points)]))
    array = np.stack(errors)
    rms = np.sqrt(np.mean(np.sum(array**2, axis=3), axis=2))
    print("Fixed-eye offsets in pixels, prior and raised. Last pair spans raised vertical offsets.")
    for i, name in enumerate(names):
        y = array[:, 1, i, 1]
        print(name, np.round(np.r_[array[0, :, i, :].ravel(), y.min(), y.max()], 1))
    print("RMS baseline and raised · fixed eye", np.round(rms[0], 1),
          "· median", np.round(np.median(rms, axis=0), 1),
          "· improved views", np.sum(rms[:, 1] < rms[:, 0]), "/", len(rms))


if __name__ == "__main__":
    main()
