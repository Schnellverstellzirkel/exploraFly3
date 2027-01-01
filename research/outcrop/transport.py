"""Cross-check terrain projection support against the visible 3D geometry.

Read an unfiltered --material report at a horizontal crag sight in telephoto.md.
Depth neighbours are three display pixels apart. Reject occluding edges using the
smaller one-sided distance extrapolation residual in each axis. These are dry
diagnostic statistics. The pixel shader uses another, denser stencil.
"""

import argparse

import numpy as np


def planes(image, yaw, pitch, fov, step):
    h, w = image.shape[:2]
    s, c = np.sin, np.cos
    forward = np.array([s(yaw) * c(pitch), c(yaw) * c(pitch), s(pitch)])
    right = np.array([c(yaw), -s(yaw), 0])
    up = np.cross(right, forward)
    scale = 2 * np.tan(0.5 * fov) / h
    y, x = np.mgrid[0:h, 0:w].astype("f")
    phase = (step // 2 + 0.5) / step
    rays = forward + scale * (
        (x[..., None] + phase - 0.5 * w) * right + (0.5 * h - y[..., None] - phase) * up
    )
    rays = rays.astype("f")
    rays /= np.linalg.norm(rays, axis=-1, keepdims=True)
    dist = image[..., 7]

    def edge(axis):
        a, b = (np.roll(dist, j, axis=axis) for j in (1, -1))
        left = abs(2 * a - dist - np.roll(dist, 2, axis=axis)) + 0.015 * abs(dist - a)
        right = abs(2 * b - dist - np.roll(dist, -2, axis=axis)) + 0.015 * abs(b - dist)
        return np.where(left < right, dist - a, b - dist), np.minimum(left, right)

    dv, rv = edge(0)
    du, ru = edge(1)

    # Differentiate the normalized ray and range, then form a face normal.
    def delta(direction, rate):
        d = direction - rays * (rays @ direction)[..., None]
        return d * scale * (dist * (rays @ forward))[..., None] + rate[..., None] * rays

    n = np.cross(delta(right, du), delta(-up, dv))
    n /= np.maximum(1.0e-6, np.linalg.norm(n, axis=-1, keepdims=True))
    n *= np.where(np.sum(n * rays, axis=-1) > 0, -1.0, 1.0)[..., None]
    return n, -rays, np.maximum(ru, rv)


def report(path, joints):
    im = np.memmap(path, mode="r", dtype="<f4").reshape((720, 1280, 32))
    n, eye, edge = planes(im, *np.deg2rad([47.71912, 9.41393, 1.5]), 3)
    assigned = im[..., 20:23]
    dip = np.array([-0.611, 0.715, 0.34])
    dip /= np.linalg.norm(dip)
    side = np.cross(dip, [1.0, 0.0, 0.0])
    side /= np.linalg.norm(side)
    axes = np.stack([np.cross(side, dip), side, dip], axis=1)
    if joints:
        u = np.array([0.139173101, 0.990268069, 0.052407779])
        v = np.array([-0.933580426, -0.358367950, 0.140540835])
        strike = np.cross(u, v)
        strike /= np.linalg.norm(strike)
        side = np.cross(dip, strike)
        side = side / np.linalg.norm(side) + u / np.linalg.norm(u)
        side /= np.linalg.norm(side)
        axes = np.stack([strike, side, np.cross(strike, side)], axis=1)
    primary = np.argmax(abs(assigned @ axes), axis=2)
    projected = np.take_along_axis(abs(n @ axes), primary[..., None], axis=-1)[..., 0]
    incidence = (n * eye).sum(axis=2)
    view = (assigned * eye).sum(axis=2)
    y, x = np.ogrid[:720, :1280]
    measured = (edge < 0.15) & (incidence > 0.025) & (im[..., 15] > 0.99) & (view > 0)
    measured[:2, :] = measured[-2:, :] = False
    measured[:, :2] = measured[:, -2:] = False
    seam = (x * 3 > 1540) & (x * 3 < 1591) & (y * 3 > 342) & (y * 3 < 421)
    for label, valid in [("wall", measured), ("inside return", measured & seam)]:
        if not valid.any():
            raise ValueError(f"No valid samples on {label}")
        angles = (assigned[valid] * n[valid]).sum(axis=1)
        low = np.mean(projected[valid] < 0.25)
        print(
            f"{label} {valid.sum()} samples  dot<cos(45°) {np.mean(angles < 2**-0.5):.4%}  "
            f"projected area<.25 {low:.4%}"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--joints", action="store_true", help="use the joint-aligned bisector frame"
    )
    parser.add_argument("files", nargs="+")
    args = parser.parse_args()
    for filename in args.files:
        print(filename)
        report(filename, args.joints)
