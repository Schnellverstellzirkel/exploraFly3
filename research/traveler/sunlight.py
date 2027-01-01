"""Estimate a stationary distant light from moving blade shadows at native 30 Hz.

Run as python3 -m research.traveler.sunlight --equisolid pilot.mp4 [render.mp4 ...].
Omit --equisolid to reproduce the original calibration.
Build survey-receivers first. Input movies stay local. The calibration uses
the pilot movie alone. Check the rendered movies on withheld seconds.
"""

import argparse
import subprocess
from io import BytesIO
from itertools import product
from pathlib import Path

import numpy as np
from scipy.optimize import minimize
from scipy.spatial.transform import Rotation

from research.optics.chromatic import frames
from research.traveler import cabin, compare


def shutter_times(path):
    """Read the 930 exposure intervals reported by traveler-timing --meter."""
    readings = np.loadtxt(path, skiprows=2, ndmin=2)
    if readings.shape[1] < 3 or not np.array_equal(readings[:, 0], np.arange(cabin.N)):
        raise ValueError("Expected complete meter output from frame zero")
    duration = readings[:, 2]
    if not np.all(np.isfinite(duration) & (duration > 0)):
        raise ValueError("Expected positive exposure intervals")
    return duration


class Survey:
    def __init__(self, tool, points=None, meter=None, equisolid=False):
        stream = BytesIO(subprocess.check_output([tool]))
        hub, self.axis, self.right, self.shape = (
            np.fromstring(stream.readline(), sep=" ") for _ in range(4)
        )
        self.up = np.cross(self.right, self.axis)
        if points is None:
            data = np.loadtxt(stream)
            self.enamel = data[:, 0].astype(bool)
            p = data[:, 1:]
        else:
            p = np.asarray(points, dtype=float)
            self.enamel = np.zeros(len(p), dtype=bool)
        self.local = (p - hub) @ np.column_stack((self.right, self.up, -self.axis))

        t = (
            np.fromfile("assets/kerrville.track", dtype="<f4")
            .astype(float)
            .reshape(cabin.N, 16)
        )
        # Camera right/down/forward, then cabin right/forward/up to world.
        pose = Rotation.from_rotvec(t[:, 6:9]).as_matrix()
        view = Rotation.from_euler("ZXY", t[:, 3:6] * [-1, 1, 1])
        rel = Rotation.from_rotvec(t[:, [6, 8, 7]] * [1, 1, -1])
        self.to_cabin = (view * rel).inv().as_matrix()
        # Keep the original fixed shutter for reproducing earlier solves.
        duration = shutter_times(meter) if meter is not None else 0.00031
        self.travel = duration * t[:, 15]
        self.phase = np.empty((len(t), len(p)))
        self.lookup = np.empty((len(t), len(p)), np.int32)
        camera = p[:, [0, 2, 1]] * [1, -1, 1]
        f = cabin.K[0, 0]
        dims = [compare.WIDTH, compare.HEIGHT]
        masks = [compare.support(135), compare.support(0)]
        previous = None
        for i, key in enumerate(t):
            c = camera @ pose[i].T + key[9:12]
            slopes = c[:, :2] / c[:, 2:]
            uv = slopes * f + cabin.K[:2, 2]
            # Rolling displacement follows one surface point through time.
            if previous is None:
                previous = uv
            shift = cabin.rolling_offset(np.stack((previous, uv)), equisolid)[-1]
            x, y = np.floor(uv + shift).astype(int).T
            previous = uv
            valid = (x > 8) & (x < dims[0] - 8) & (y > 8) & (y < dims[1] - 8)
            valid[valid] &= masks[i < 135][y[valid], x[valid]] != 0
            self.lookup[i] = np.where(valid, y * compare.WIDTH + x, -1)
            sensor = cabin.sensor_position(slopes, equisolid)
            self.phase[i] = key[12] + sensor @ (key[13:15] * f / dims)

    def sample(self, path, start):
        y = np.empty_like(self.phase, dtype=np.float32)
        for i, (luma, _, _) in enumerate(frames(path, start, cabin.N)):
            y[i] = luma.ravel()[self.lookup[i]]
        y[self.lookup < 0] = 0
        return y

    def section(self, r):
        """Return axial chord and pitch tangent for current and legacy probes."""
        radius, root, lead, knee, wide, taper, tip = self.shape[:7]
        u = np.clip((r - knee) / (radius - knee), 0, 1)
        z = np.clip((r - tip) / (radius - tip), 0, 1)
        if len(self.shape) == 9:
            roll, shift = u**1.5, 0
        else:
            roll, shift = u * u, self.shape[9]
        return (wide - taper * roll) * np.sqrt(1 - z * z), lead / (np.maximum(root, r) + shift)

    def coverage(self, light, t, j):
        # Geometry and projected pitched chord from blade.glsl. Soften
        # footprint and tip tests for uncertainty in the survey and solve.
        radius, slope, bend = self.shape[[0, 7, 8]]
        lamp = self.to_cabin @ light
        dx = (lamp @ self.right) / (lamp @ self.axis)
        dy = (lamp @ self.up) / (lamp @ self.axis)
        x, y, d = self.local[j].T
        x, y = x + d * dx[t], y + d * dy[t]
        r = np.hypot(x, y)
        si, co = np.sin(self.phase[t, j]), np.cos(self.phase[t, j])
        hand = np.sign(x * si + y * co)
        offset = hand * (x * co - y * si) - (r - 0.72) * (slope + bend * (r - 0.72))
        chord, pitch = self.section(r)
        projected = (dx[t] * co - dy[t] * si) * hand
        chord *= 1 - pitch * projected
        width = np.hypot(0.020, r * self.travel[t])
        return np.clip(0.5 + (0.5 * chord - np.abs(offset)) / width, 0, 1) * np.clip(
            0.5 + (radius - r) / 0.025, 0, 1
        )


def pulse(y):
    return 0.5 * (np.roll(y, 1, axis=0) + np.roll(y, -1, axis=0)) - y


def samples(survey, source):
    adjacent = np.minimum(np.roll(source, 1, 0), np.roll(source, -1, 0))
    enamel = (adjacent > 178) & (source > 90)
    cloth = (adjacent > 52) & (source > 20) & (source < 165)
    t, j = np.nonzero(np.where(survey.enamel, enamel, cloth))
    # Keep both neighbours on the same side of each 1 s holdout boundary.
    same = (t % 30 > 0) & (t % 30 < 29)
    t, j = t[same], j[same]
    return t, j, (t // 30) % 3 == 1


def fit(survey, t, j, dark):
    # Profile out a non-negative contrast per material. One direction must
    # explain both shadow timing and disappearance beyond the blade tips.
    groups = []
    for enamel in [True, False]:
        q = np.flatnonzero(survey.enamel[j] == enamel)
        weight = np.count_nonzero(dark[q] > 20)
        if not weight:
            raise ValueError("No blade crossings on one of the receivers")
        q = q[::8]
        y = dark[q].clip(0, 70)
        groups.append((t[q], j[q], y, weight))

    def loss(v):
        total = 0.0
        for indices, points, y, weight in groups:
            cover = survey.coverage([v[0], 0.9, v[1]], indices, points)
            total += weight * (
                1 - (cover @ y) ** 2 / max(1e-8, (cover @ cover) * (y @ y))
            )
        return total

    # A blade has two lobes and a finite extent. Search the forward
    # quadrant before local refinement to avoid a secondary optimum.
    seeds = product(np.arange(-7, 0) * 0.10, np.arange(1, 8) * 0.10)
    result = minimize(
        loss,
        min(seeds, key=loss),
        method="Nelder-Mead",
        bounds=[(-0.8, 0.0), (0.08, 0.85)],
        options={"xatol": 0.0003},
    )
    if not result.success:
        raise RuntimeError(result.message)
    return np.array([result.x[0], 0.9, result.x[1]])


def run(survey, reference, movies):
    source = survey.sample(reference, 118)
    t, j, check = samples(survey, source)
    dark = pulse(source)[t, j]
    for label, q in [
        ("train", ~check),
        ("early", (~check) & (t < 310)),
        ("middle", (~check) & (t >= 310) & (t < 620)),
        ("late", (~check) & (t >= 620)),
    ]:
        light = fit(survey, t[q], j[q], dark[q])
        az = np.degrees(np.arctan2(light[0], light[1]))
        elevation = np.degrees(np.arctan2(light[2], np.hypot(*light[:2])))
        print(
            f"{label}  {light.round(4)}  azimuth {az:.2f}°  elevation {elevation:.2f}°"
        )
    t, j, dark = t[check], j[check], dark[check]
    for path in movies:
        movie = survey.sample(path, 0)
        rendered = pulse(movie)[t, j]
        for label, enamel in [("cowling", True), ("felt", False)]:
            use = survey.enamel[j] == enamel
            delta = np.abs(movie[t[use], j[use]] - source[t[use], j[use]])
            events = use & (dark > 20)
            error = np.abs(rendered[use] - dark[use])
            corr = np.corrcoef(rendered[use], dark[use])[0, 1]
            print(
                f"{path} {label}  n {use.sum()}  Y MAE {delta.mean():.2f}  "
                f"pulse MAE {error.mean():.2f}  r {corr:.3f}  "
                f"pilot events {events.sum()}  recovered >15 {np.mean(rendered[events] > 15):.1%}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("movies", type=Path, nargs="*")
    parser.add_argument("--meter", type=Path, help="traveler-timing log for a variable shutter")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    parser.add_argument(
        "--equisolid", action="store_true", help="use the revised Traveler scan"
    )
    args = parser.parse_args()
    run(
        Survey(args.probe, meter=args.meter, equisolid=args.equisolid), args.reference, args.movies
    )
