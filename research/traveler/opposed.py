"""Measure simultaneously visible AA-5 arms and compare physical scan laws.

Use the original sensor calibration to hold the measurement strips fixed.
Supply the two shots with 57.6 and 63 mm taper before changing the scan.
See rotor.md for controls, labels, units and sources.
"""

import argparse
from pathlib import Path

import blade_meter
import numpy as np
import rotor_scan as scan
from scipy.optimize import least_squares

from research.optics.chromatic import frames
from research.traveler import compare


class Profiles:
    def __init__(self, path, strips, start=0):
        s, y = strips.scan(a for a, _, _ in frames(path, start, compare.FRAMES))
        self.centre, self.width, self.rise, weight = scan.measure_profiles(
            strips.radius, s, y
        )
        left, right = y[:, 4:23], y[:, -23:-4]
        skew = abs(left.mean(1) - right.mean(1))
        spread = np.maximum(left.std(1), right.std(1))
        self.valid = (weight > 0.30) & (spread < 7) & (skew < 11)
        self.mid = y[:, abs(s) < 5].mean(1)
        self.pulse = y[:, abs(s) <= 72]
        dip = 0.5 * (left.mean(1) + right.mean(1)) - self.mid
        self.visible = (spread < 10) & (skew < 15) & (dip > 8)


def opposed(frame, r, x, arm):
    # Match the same 16 mm station in one exposure. Exclude the denser
    # tip probes and roots that would pair the same arm with itself.
    k = 100 * frame + np.rint((r - 0.26) / 0.016).astype(int)
    index = np.full(100 * compare.FRAMES, -1, int)
    keep = (x > 0) & (r < 0.905)
    index[k[keep]] = np.flatnonzero(keep)
    left = np.flatnonzero((x < 0) & (r < 0.905))
    right = index[k[left]]
    ok = (right >= 0) & (arm[left] * arm[right] < 0)
    return left[ok], right[ok]


def fit_width(u2, width):
    return least_squares(
        lambda p: p[0] - p[1] * u2 - width,
        [123.0, 60.0],
        loss="soft_l1",
        f_scale=3,
    ).x.round(2)


def measure(args):
    n = compare.FRAMES
    track = np.fromfile("assets/kerrville.track", "<f4").astype(float).reshape(n, 16)
    labels = np.memmap(args.labels, "u1", "r", shape=(n, 270, 480))
    shutter = np.loadtxt(args.meter, skiprows=2)[:, 2]
    camera = blade_meter.Shaft(track, args.probe)
    strips = camera.strips(track, labels)
    t, r, uv = strips.frame, strips.radius, strips.uv
    held = (t // 30) % 3 == 1
    pilot = Profiles(args.pilot, strips, 118)
    old = Profiles(args.control, strips)
    taper = Profiles(args.taper, strips)
    profiles = [pilot, old, taper] + [Profiles(path, strips) for path in args.trials]

    _, axis, right, up = scan.shaft(camera.change)
    x, y = camera.hit(t, uv, camera.change)
    slope = (uv - scan.MID) / scan.FOCAL
    ray = camera.r[t, 2] + camera.r[t, 0] * slope[:, :1] + camera.r[t, 1] * slope[:, 1:]
    tangent = (right * y[:, None] - up * x[:, None]) / r[:, None]
    pitch = 0.3102 / (np.maximum(0.3048, r) + 0.216)
    factor = 1 - pitch * np.sum(ray * tangent, axis=1) / (ray @ axis)
    u2 = np.maximum(0, (r - 0.457) / (0.9271 - 0.457)) ** 2
    width = 123 - 57.6 * u2
    observed = width + (pilot.width - old.width) / factor

    angle = np.sum(scan.sensor_position(uv, True) * track[t, 13:15], axis=1)
    phase = track[t, 12] + angle
    arm = x * np.sin(phase) + y * np.cos(phase)
    a, b = opposed(t, r, x, arm)
    speed = track[:, 15]
    acceleration = 30 * np.gradient(speed)
    delta = angle / speed[t]
    travel = 1000 * r * speed[t] * shutter[t]
    drift = 1000 * r * abs(acceleration[t] * delta)
    print(
        len(t),
        "strips. Acceleration corrections to centre and travel, peak mm",
        np.round([(0.5 * drift * abs(delta)).max(), (drift * shutter[t]).max()], 5),
    )
    valid = pilot.valid & old.valid & (r > 0.32) & (r < 0.878)
    valid &= travel < 0.8 * width * factor
    for name, group in [
        ("fit", ~held),
        ("check", held),
        ("A", arm > 0),
        ("B", arm < 0),
    ]:
        use = valid[a] & valid[b] & group[a]
        i, j = a[use], b[use]
        mean = fit_width((u2[i] + u2[j]) / 2, (observed[i] + observed[j]) / 2)
        print(
            name,
            len(i),
            "pairs. Width/taper, left, right",
            mean,
            fit_width(u2[i], observed[i]),
            fit_width(u2[j], observed[j]),
        )

    # Convert the change of row time to signed transverse distance on
    # the disk. Use a single linearization for every projection family.
    z = np.linalg.norm(slope, axis=1)
    theta = np.arctan(z)
    base = z / np.sqrt(1 + 2 * z**2 / 3)
    valid = pilot.valid & taper.valid & (r > 0.32) & (r < 0.915)
    valid &= travel < 0.9 * width * factor
    laws = {
        "rectilinear": z,
        "stereographic": 2 * np.tan(theta / 2),
        "orthographic": np.sin(theta),
        "equidistant": theta,
        "prior": base,
        "equisolid": 2 * np.sin(theta / 2),
    }
    check = held & valid
    for name, radius in laws.items():
        ratio = np.divide(radius, base, out=np.ones_like(base), where=base > 0)
        shift = 1000 * r * angle * (ratio - 1)
        error = abs(taper.centre - pilot.centre + shift) / strips.mm_per_pixel
        print(
            name,
            "centre MAE fit, held, left, right, p90 held",
            np.round(
                [
                    error[valid & ~held].mean(),
                    error[check].mean(),
                    error[check & (x < 0)].mean(),
                    error[check & (x > 0)].mean(),
                    np.percentile(error[check], 90),
                ],
                3,
            ),
        )

    visible = pilot.visible & old.visible & held & (r > 0.32) & (r < 0.92)
    for path, profile in zip([args.control, args.taper, *args.trials], profiles[1:]):
        error = abs(profile.centre - pilot.centre) / strips.mm_per_pixel
        print(
            path,
            "measured held centre MAE, p90 px",
            np.round([error[check].mean(), np.percentile(error[check], 90)], 3),
        )
        mid = profile.mid[visible] - pilot.mid[visible]
        pulse = profile.pulse[visible] - pilot.pulse[visible]
        print(
            visible.sum(),
            "held strips. Bias, core MAE, pulse MAE",
            np.round([mid.mean(), abs(mid).mean(), abs(pulse).mean()], 3),
        )
    for lo, hi in [(0.4, 0.8), (0.8, 0.9)]:
        select = visible[a] & visible[b] & (r[a] >= lo) & (r[a] < hi)
        i, j = a[select], b[select]
        print(
            len(i),
            "pairs, median left minus right Y' at",
            lo,
            "to",
            hi,
            "m",
            np.round([np.median(p.mid[i] - p.mid[j]) for p in profiles], 2),
        )
        for side, k in [("left", i), ("right", j)]:
            print(
                side,
                "mean centre Y' bias",
                np.round([(p.mid[k] - pilot.mid[k]).mean() for p in profiles[1:]], 2),
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ["pilot", "control", "taper", "labels", "meter"]:
        parser.add_argument(key, type=Path)
    parser.add_argument("trials", type=Path, nargs="*")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    measure(parser.parse_args())
