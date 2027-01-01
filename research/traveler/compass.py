"""Measure the overhead magnetic compass in a native 30 Hz approach."""

import argparse
import re
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

from research.optics.chromatic import frames
from research.traveler import eye_survey


def vector(header, name):
    text = Path("shaders", f"traveler_{header}.inc").read_text()
    fields = re.search(rf"\b{name}=vec3\((.*?)\)", text)[1]
    return np.fromstring(fields, sep=",")


def project(track, depth=4.64):
    # Approximate the effective optical depth of the moving card by
    # a plane. The renderer accounts for the refraction at each eye.
    right, up, forward = (
        vector("compass", "dial" + k) for k in ("Right", "Up", "Forward")
    )
    origin = np.array([720 / 1575, 1, 463 / 1575]) * 623
    center = origin + right * 41.15 - up * 50.8 + forward * depth
    square = np.array([[-36, -36], [36, -36], [-36, 36], [36, 36]], np.float32)
    xyz = center + square[:, :1] * right - square[:, 1:] * up
    uv = eye_survey.project(track, 0.001 * xyz[:, [0, 2, 1]] * [1, -1, 1])
    return square, (uv - 0.5).astype("f")


def measure(movie, start, track, depth=4.64):
    square, uv = project(track, depth)
    theta = np.radians(np.arange(360))
    polar = np.stack([np.sin(theta), -np.cos(theta)], axis=-1)
    radii = np.r_[20.9:25.2:0.6, 30:33.1:0.6]
    grid = (polar * radii[:, None, None]).astype("f")
    signal = np.empty((len(track), 2), complex)
    for i, (y, _, _) in enumerate(frames(movie, start, len(track))):
        matrix = cv.getPerspectiveTransform(square, uv[i])
        q = cv.perspectiveTransform(grid, matrix)
        valid = ((q >= 5) & (q < [1915, 1075])).all(axis=-1)
        value = cv.remap(y, q, None, cv.INTER_LINEAR).astype("f") * (255 / 219)
        for k, (rows, freq) in enumerate(((slice(0, 8), 12), (slice(8, None), 36))):
            # Remove illumination falloff. Normalize the low pass over
            # visible angles when only a sector is in the image.
            edge = valid[rows].mean(axis=0)
            arc = (value[rows] * valid[rows]).mean(axis=0)
            smooth = gaussian_filter1d(arc, 6, mode="wrap")
            kernel = gaussian_filter1d(edge, 6, mode="wrap")
            hp = arc - edge * smooth / np.maximum(kernel, 0.001)
            signal[i, k] = np.fft.rfft(hp)[freq] / len(theta)

    # The visible pair at twelve o'clock is 12 and 15. Use the label
    # harmonic to resolve the 10 degree ambiguity of the major ticks.
    def near(z, n, bearing):
        offset = np.angle(z * np.exp(-1j * np.radians(n * bearing)), deg=True)
        return bearing + offset / n

    labels, ticks = signal.T
    coarse = near(labels, 12, 125)
    precise = near(ticks, 36, coarse)
    ok = (abs(labels) > 0.43) & (abs(ticks) > 1.0) & (abs(coarse - precise) < 2.0)
    return precise, ok


def attitude(track):
    # Mirror ApproachTrack::pose and traveler::datum. Only the aircraft
    # axes, never the head orientation, belong in the magnetic model.
    view = Rotation.from_euler("ZXY", track[:, 3:6] * [-1, 1, 1])
    relative = Rotation.from_rotvec(track[:, [6, 8, 7]] * [1, 1, -1])
    forward = vector("axis", "axis")
    right = vector("axis", "right")
    right = right * 0.9968484 + np.cross(right, forward) * 0.0793292
    return (view * relative).as_matrix() @ np.stack([right, forward], axis=-1)


def report(track, observed, ok):
    plane = attitude(track)
    test = np.arange(len(track)) // 30 % 3 == 1

    def residual(parameters):
        azimuth, dip = np.radians(parameters)
        field = np.array([-np.sin(azimuth), np.cos(azimuth), -np.tan(dip)])
        x, y = (field @ plane).T
        return np.degrees(np.arctan2(-x, y)) - observed

    fit = least_squares(lambda p: residual(p)[ok & ~test], [125, 45], loss="soft_l1")
    print("Robust fit, runway heading and effective dip", fit.x.round(2))
    print(
        "Visible headings, percentiles 1 and 99", np.percentile(observed[ok], [1, 99])
    )
    for name, mask in (("fit", ok & ~test), ("check", ok & test), ("all", ok)):
        print(name, np.sum(mask), "readings, mean and p90 absolute errors in degrees")
        for model in ([np.degrees(2.256), 0], [125.58, 46.05], fit.x):
            d = abs(residual(model)[mask])
            print(
                np.round(model, 2), round(d.mean(), 3), round(np.percentile(d, 90), 3)
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("movie")
    parser.add_argument("--start", type=float, default=118)
    parser.add_argument("--track", default="assets/kerrville.track")
    parser.add_argument(
        "--depth", type=float, default=4.64, help="effective card depth in mm"
    )
    options = parser.parse_args()
    track = np.fromfile(options.track, "<f4").astype(float).reshape(-1, 16)
    report(track, *measure(options.movie, options.start, track, options.depth))
