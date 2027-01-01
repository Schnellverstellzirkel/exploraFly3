"""Cross-check Traveler propeller geometry and dimensional thrust.

See rotor.md for station sources and how to generate a nominal reference.
"""

import argparse
import math
from pathlib import Path

import blade_meter
import loading
import numpy as np
import rotor_scan
from scipy.integrate import quad
from scipy.optimize import brentq, least_squares

from research.optics.chromatic import frames
from research.traveler import compare, sunlight


def sections():
    # Nominal McCauley 1C172 station midpoints in mm, section angles
    # interpolated halfway between the 58 and 60 inch pitch series.
    r = 0.0254 * np.array([15, 18, 24, 30, 33, 36])
    angle = np.deg2rad([27.40, 24.85, 20.575, 17.575, 16.375, 15.375])
    chord = np.array([139.7, 138.43, 127.0, 106.68, 91.44, 74.93]) * np.cos(angle)
    pitch = least_squares(lambda p: np.arctan(p[0] / (r + p[1])) - angle, [0.31, 0.21])

    def residual(p):
        knee, width, taper = p
        u = np.maximum(0, (r - knee) / (0.9271 - knee))
        return width - taper * u**2 - chord

    result = least_squares(residual, [0.46, 125, 55])
    print(
        "Pitch numerator and shift (m)",
        pitch.x,
        "max deg",
        abs(np.rad2deg(pitch.fun)).max(),
    )
    print(
        "Knee (m), nominal width and taper (mm)",
        result.x,
        "max mm",
        abs(result.fun).max(),
    )


def survey(paths, probe):
    # Correct the measured chord for projection along the actual ray.
    pilot, nominal, classes, meter = paths
    n = compare.FRAMES
    track = (
        np.fromfile("assets/kerrville.track", dtype="<f4").astype(float).reshape(n, 16)
    )
    labels = np.memmap(classes, "u1", "r", shape=(n, 270, 480))
    camera = blade_meter.Shaft(track, probe)
    strips = camera.strips(track, labels)
    t, r = strips.frame, strips.radius

    def crossing(path, start):
        s, y = strips.scan(img for img, _, _ in frames(path, start, n))
        left, right = y[:, :20], y[:, -20:]
        good = abs(left.mean(1) - right.mean(1)) < 12
        good &= (left.std(1) < 7) & (right.std(1) < 7)
        _, width, _, weight = rotor_scan.measure_profiles(r, s, y)
        return width, good & (weight > 0.3)

    a, ok = crossing(pilot, 118)
    b, valid = crossing(nominal, 0)
    _, axis, right, up = rotor_scan.shaft(camera.change)
    x, y = camera.hit(t, strips.uv, camera.change)
    tangent = (right * y[:, None] - up * x[:, None]) / r[:, None]
    uv = (strips.uv - rotor_scan.MID) / rotor_scan.FOCAL
    ray = camera.r[t, 2] + camera.r[t, 0] * uv[:, :1] + camera.r[t, 1] * uv[:, 1:]
    pitch = 0.3102 / (np.maximum(0.3048, r) + 0.216)
    factor = 1 - pitch * np.sum(ray * tangent, axis=1) / (ray @ axis)
    u = np.maximum(0, (r - 0.457) / (0.9271 - 0.457))
    width = 124.8 - 55.7 * u**2
    duration = sunlight.shutter_times(meter)
    travel = 1000 * r * track[t, 15] * duration[t]
    ok &= valid & (r > 0.32) & (r < 0.878) & (travel < 0.8 * width * factor)
    observed = width + (a - b) / factor
    for name, mask in [("fit", (t // 30) % 3 != 1), ("check", (t // 30) % 3 == 1)]:
        k = ok & mask
        result = least_squares(
            lambda p, k=k: p[0] - p[1] * u[k] ** 2 - observed[k],
            [124.8, 55.7],
            loss="soft_l1",
            f_scale=3,
        )
        print(name, k.sum(), "width and taper (mm)", result.x.round(2))


def thrust(d, rpm, speed):
    # Independent dimensional integration. Use adaptive Gauss-Kronrod
    # quadrature and a bracketed root, without the runtime load curve.
    radius, density = d["radius"], 1.17
    omega = rpm * math.pi / 30

    def force(r, induced):
        t = r * omega
        v = speed + induced
        beta = math.atan(d["bladeLead"] / (max(r, d["pitchRoot"]) + d["pitchShift"]))
        u = max(0, (r - d["bladeBreak"]) / (radius - d["bladeBreak"]))
        tip = max(0, (r - d["tipStart"]) / (radius - d["tipStart"]))
        chord = (
            (d["wideChord"] - d["taper"] * u**2)
            * math.sqrt(1 - tip**2)
            / math.cos(beta)
        )
        alpha = beta + math.radians(2) - math.atan2(v, t)
        s = math.sin(alpha)
        attached = 1 / (1 + (s / 0.27) ** 8)
        cl = (1.86 + 3.99 * attached) * s * math.cos(alpha)
        cd = 0.013 + 0.020 * cl**2 + 1.86 * (1 - attached) * s**2
        return density * math.hypot(t, v) * chord * (cl * t - cd * v)

    def integral(w):
        knots = [d[k] for k in ("pitchRoot", "bladeBreak", "tipStart")]
        return quad(
            force,
            loading.ROOT,
            radius,
            args=(w,),
            points=knots,
            epsabs=1e-8,
            epsrel=5e-13,
        )[0]

    def error(w):
        return integral(w) - 2 * density * math.pi * radius**2 * w * (speed + w)

    return integral(brentq(error, -speed / 2, 1000, xtol=1e-12))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--survey", type=Path, nargs=4, metavar=("PILOT", "NOMINAL", "LABELS", "METER")
    )
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    args = parser.parse_args()
    sections()
    if args.survey:
        survey(args.survey, args.probe)
    for rpm, v in [(2300, 0), (2020, 43.2), (0, 43.2)]:
        print(f"{rpm} rpm at {v} m/s  {thrust(loading.measurements(), rpm, v):.6f} N")
