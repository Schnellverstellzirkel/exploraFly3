"""Estimate camera bank relative to the photographed panel, including sensitivity.

The device corners alone do not determine the panel's relation to the glider.
Assume the panel's lateral axis is parallel to the wings. Vary pitch separately.
"""
from math import asin, atan2, degrees, radians, sin
import numpy as np
from align import NOMINAL, axes
from chart import CORNERS, plane


def orientation(m):
    return np.array([degrees(atan2(m[0, 1], m[1, 1])) % 360, degrees(asin(m[2, 1])),
                     degrees(atan2(-m[2, 0], m[2, 2]))])


def mount(q, corners, pitch=0.):
    # Camera coordinates are right-forward-up. Image axes are right-down.
    k = [[q[6], 359.5, 0], [0, 640., -q[6]], [0, 1, 0]]
    x, down, _ = np.linalg.solve(k, plane(corners)).T
    x /= np.linalg.norm(x)
    down /= np.linalg.norm(down)
    approx = np.column_stack((x, np.cross(x, down), -down))
    u, _, v = np.linalg.svd(approx)
    camera = axes(*q[3:6])
    panel = camera @ u @ v
    # Hold the lateral axis fixed. The panel tilt around it is unknown.
    y, z = panel[2, 1:]
    angle = asin(sin(radians(pitch)) / np.hypot(y, z)) - atan2(y, z)
    body = panel @ axes(0, degrees(angle), 0)
    local = orientation(body.T @ camera)
    local[0] = (local[0] + 180) % 360 - 180
    return np.r_[orientation(body), local]


if __name__ == "__main__":
    q = NOMINAL
    print("Estimated body heading, pitch, bank, camera-relative yaw, pitch, bank")
    for p in (0., -3., 3.):
        print(np.round(mount(q, CORNERS, p), 3))
    rng = np.random.default_rng(128)
    trials = [mount(q, CORNERS + rng.normal(0, 1.5, (4, 2))) for _ in range(512)]
    print("Illustrative p10/p50/p90 with 1.5 px independent Gaussian perturbations")
    print(np.round(np.percentile(trials, [10, 50, 90], axis=0), 2))
    dimensions = np.array([719, 1280, np.hypot(719, 1280)])
    print("Horizontal, vertical, diagonal FOV", np.round(np.degrees(2*np.arctan(.5*dimensions/q[6])), 3))
    print("Diagonal 35 mm equivalent %.2f mm" % (q[6]*np.hypot(36, 24)/dimensions[2]))
