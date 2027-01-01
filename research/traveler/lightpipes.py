"""Measure four light pipes and their common dimmer on the cockpit receiver.

Run as python3 -m research.traveler.lightpipes --equisolid pilot.mp4 [render.mp4 ...].
Omit --equisolid to reproduce the original calibration.
The carrier estimate is ambiguous at 30 Hz. Test predicted intensities on
odd whole seconds, with all calibration on the other seconds.
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

from research.traveler import cabin, compare, receiver

HZ = 30
TRAIN = np.arange(cabin.N) // HZ % 2 == 0
GREEN = np.array([True, False, True, True])
LUMA = np.array([0.0722, 0.7152, 0.2126], "f")


def predictions(track, equisolid=False):
    # Approximate survey bearings in the reference head pose. The silver
    # to dark join is independently visible even when all lamps are off.
    k = np.arange(4)
    led = receiver.rays(1862.0 + 22.5 * k, 922.0 - 0.6 * k, 0.89)
    seam = receiver.rays(1820.0, 910.0, 0.89)
    points = np.vstack((seam, led))[:, [0, 2, 1]] * [1, -1, 1]
    rotation = Rotation.from_rotvec(track[:, 6:9]).as_matrix()
    camera = np.einsum("tij,kj->tki", rotation, points) + track[:, None, 9:12]
    uv = cabin.K[:2, 2] + cabin.K[0, 0] * camera[:, :, :2] / camera[:, :, 2:]
    return uv + cabin.rolling_offset(uv, equisolid)


def observe(frames, uv):
    def offsets(x, y):
        return np.stack(np.meshgrid(np.arange(-x, x + 1), np.arange(-y, y + 1)), -1)

    # Leave an extra native pixel clear around the padded title blocks.
    masks = [cv.erode(compare.support(i), np.ones((3, 3), "u1")) for i in [135, 0]]
    profile = offsets(32, 5) + [0, 2]
    aperture = offsets(7, 4)
    peaks = np.full((cabin.N, 4), np.nan)
    centres = uv[:, 1:].copy()

    def read(frame, i, points):
        p = np.float32(points - 0.5)
        chip = cv.remap(frame, p, None, cv.INTER_LINEAR).astype("f")
        mask = cv.remap(masks[i < 135], p, None, cv.INTER_LINEAR)
        chip[mask != 255] = np.nan
        return chip

    for i, frame in enumerate(frames):
        # A local 5 px contrast peak registers all the lamps in one
        # operation. Reject obscured and ambiguous joins.
        row = (read(frame, i, uv[i, 0] + profile) @ LUMA).mean(axis=0)
        contrast = np.nan_to_num(row[:-5] - row[5:])
        j = contrast.argmax()
        if contrast[j] < 85:
            continue
        centres[i, :, 0] += j + 2.5 - 32
        probes = centres[i, :, None, None] + aperture
        sample = read(frame, i, probes.reshape(-1, 15, 2)).reshape(4, -1, 3)
        signals = np.where(GREEN[:, None], sample[:, :, 1], sample[:, :, 0])
        peaks[i] = signals.max(axis=1)
    return centres, peaks


def delay(centres, track, equisolid=False):
    # Use the same physical scan gradient and frame-local shaft speed as
    # the independent rotor solve. The result is seconds from mid-frame.
    f = cabin.K[0, 0]
    slopes = (centres - cabin.K[:2, 2]) / f
    scan = cabin.sensor_position(slopes, equisolid)
    gradient = track[:, 13:15] * (f / np.array([compare.WIDTH, compare.HEIGHT]))
    return np.sum(scan * gradient[:, None], axis=-1) / track[:, 15:]


def amplitude(phase, carrier, duty):
    # Exposure integral of a periodic rectangular drive.
    span = 0.00031 * abs(carrier)

    def charge(x):
        return duty * np.floor(x) + np.minimum(np.mod(x, 1), duty)

    a = phase + 0.5 * duty
    return ((charge(a + 0.5 * span) - charge(a - 0.5 * span)) / span).clip(0, 1)


def calibrate(peaks, times):
    i, j = np.nonzero(np.isfinite(peaks) & GREEN)
    train = TRAIN[i]
    if train.sum() < 3:
        raise ValueError("Not enough unoccluded receiver observations")
    value = ((peaks[i, j] - 90.0) / 132.0).clip(0.0, 1.0)
    t = i / HZ + times[i, j]
    y = value[train] - value[train].mean()

    # Find the apparent frequency in the Nyquist interval, then allow
    # every alias up to about 1.5 kHz. Keep signed frequency during the
    # search. Negative aliases reverse the phase on the positive carrier.
    def peak(freq, times):
        z = np.exp(-2j * np.pi * freq[:, None] * times[None])
        scores = (z * y).mean(axis=1)
        k = np.abs(scores).argmax()
        return abs(scores[k]), freq[k], np.angle(scores[k]) / (2 * np.pi)

    _, apparent, _ = peak(np.arange(0.1, HZ / 2, 0.002), i[train] / HZ)
    print(f"Apparent peak {apparent:.3f} Hz")
    candidates = []
    for alias in range(-50, 51):
        grid = alias * HZ + apparent + np.arange(-0.062, 0.08, 0.001)
        candidates.append(peak(grid, t[train]))

    def predicted(params, base):
        delta, phase, duty, gamma = params
        f = base + delta
        return amplitude(f * t + phase, f, duty) ** gamma

    # Gamma models the camera response to partial pulses. Compare the
    # fitted shape with held-out lamps only after selecting the carrier.
    best = None
    for _, base, phase in sorted(candidates, reverse=True)[:35]:
        fit = least_squares(
            lambda x, base=base: predicted(x, base)[train] - value[train],
            [0.0, phase, 0.24, 0.46],
            bounds=([-0.03, -2, 0.07, 0.15], [0.03, 2, 0.56, 1.0]),
            loss="soft_l1",
            f_scale=0.26,
        )
        if best is None or fit.cost < best[0]:
            best = fit.cost, fit.x, base
    _, params, base = best
    carrier = base + params[0]
    print(
        f"Candidate {abs(carrier):.5f} Hz, phase {np.sign(carrier) * params[1]:.4f}, "
        f"duty {params[2]:.3f}, response exponent {params[3]:.2f}"
    )
    report(value, predicted(params, base), train)


def report(source, rendered, train):
    for name, mask in [("fit", train), ("check", ~train)]:
        use = mask & np.isfinite(source) & np.isfinite(rendered)
        a, b = source[use], rendered[use]
        if len(a) < 3:
            continue
        r = f"{np.corrcoef(a, b)[0, 1]:.3f}" if a.std() and b.std() else "constant"
        print(f"{name} N {len(a):3d}, r {r}, MAE {np.mean(abs(a - b)):.3f}")


def run(pilot, movies, path, equisolid=False):
    track = np.fromfile(path, "<f4").astype(float).reshape(cabin.N, 16)
    uv = predictions(track, equisolid)
    centres, peaks = observe(compare.film(pilot, 118), uv)
    calibrate(peaks, delay(centres, track, equisolid))
    for movie in movies:
        _, rendered = observe(compare.film(movie, 0), uv)
        for k in range(4):
            print(movie, "lamp", k + 1)
            report(peaks[:, k], rendered[:, k], TRAIN)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pilot", type=Path)
    parser.add_argument("movies", type=Path, nargs="*")
    parser.add_argument("--track", default=Path("assets/kerrville.track"), type=Path)
    parser.add_argument(
        "--equisolid", action="store_true", help="use the revised Traveler scan"
    )
    args = parser.parse_args()
    run(args.pilot, args.movies, args.track, args.equisolid)
