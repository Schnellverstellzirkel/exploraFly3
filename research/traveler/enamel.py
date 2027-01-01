"""Measure propeller crossings at fixed cowl bearings. See enamel.md for inputs."""

import argparse
import subprocess
from io import BytesIO
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation

from research.traveler import cowl, sunlight


def occultation(s, t, j, ray, spread):
    """Short exposure branch of blade.glsl. Ignore the fine paint normals."""
    radius, root, lead, knee, chord, taper, tip, slope, bend = s.shape
    x, y, d = s.local[j].T
    forward = ray @ s.axis
    depth = d / np.maximum(.001, forward)
    dx, dy = ray @ s.right, ray @ s.up
    x, y = x + depth * dx, y + depth * dy
    r = np.hypot(x, y)
    angle = s.phase[t, j]
    sn, cs = np.sin(angle), np.cos(angle)
    hand = np.where(x * sn + y * cs < 0., -1., 1.)
    midpoint = hand * (x * cs - y * sn) - (r - .72) * (slope + (r - .72) * bend)
    projection = np.clip(hand * (dx * cs - dy * sn) / np.maximum(.001, forward), -1., 1.)
    a = np.clip((r - knee) / (radius - knee), 0., 1.)
    z = np.clip((r - tip) / (radius - tip), 0., 1.)
    half = .5 * (chord - taper * a ** 1.5) * np.sqrt(1. - z * z)
    half *= 1. - lead * projection / np.maximum(root, r)
    width = np.maximum(.009, depth * spread)
    sweep = np.maximum(.00001, s.travel[t] * r)

    def integral(edge):
        distance = np.maximum(0., .5 * (width + sweep) - abs(edge))
        f = np.minimum(np.minimum(width, sweep), distance)
        area = f * (distance - .5 * f) / (width * sweep)
        return np.where(edge > 0., 1. - area, area)

    coverage = integral(midpoint + half) - integral(midpoint - half)
    return np.where((forward > .001) & (r < radius), coverage, 0.)


def rays(s, points, normals, t, j):
    track = np.fromfile("assets/kerrville.track", dtype="<f4").astype(float).reshape(-1, 16)
    origin = Rotation.from_rotvec(track[:, 6:9]).inv().apply(-track[:, 9:12])
    eyes = origin[:, [0, 2, 1]] * [1, 1, -1]
    light = np.array([-.34, .90, .39])
    sun = s.to_cabin @ (light / np.linalg.norm(light))
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    view = eyes[t] - points[j]
    view /= np.linalg.norm(view, axis=1, keepdims=True)
    mirror = 2 * np.sum(normals[j] * view, axis=1, keepdims=True) * normals[j] - view
    return occultation(s, t, j, sun[t], .0093), occultation(s, t, j, mirror, .054)


def measure(args):
    output = subprocess.check_output([args.probe, "--enamel"])
    points, normals = np.hsplit(np.loadtxt(BytesIO(output), skiprows=4), 2)
    s = sunlight.Survey(args.probe, points)
    s.enamel[:] = True
    pilot = s.sample(args.pilot, 118)
    t, j, held = sunlight.samples(s, pilot)
    sun, mirror = rays(s, points, normals, t, j)
    observed = sunlight.pulse(pilot)[t, j]

    def scan(path, pulse):
        # Use the same bearings and training seconds for every movie.
        use = ~held & (mirror < .08) & (s.local[j, 2] > .325) & (s.local[j, 2] < .725)
        print(path, "isolated direct beam, 325 to 725 mm aft")
        cowl.range_scan(s, points, t[use], j[use], pulse[use])

    if args.scan:
        scan(args.pilot, observed)
    groups = {
        "all": t >= 0,
        "approach": t < 300,
        "threshold": (t >= 300) & (t < 570),
        "rollout": t >= 570,
        "held": held,
        "held port": held & (s.local[j, 0] < -.10),
        "held centre": held & (abs(s.local[j, 0]) <= .10),
        "held starboard": held & (s.local[j, 0] > .10),
        "held direct": held & (sun > .88) & (mirror < .06),
        "held mirror": held & (mirror > .88) & (sun < .06),
        "held overlap": held & (sun > .88) & (mirror > .82),
    }
    for path in args.movies:
        image = s.sample(path, 0)
        rendered = sunlight.pulse(image)[t, j]
        if args.scan:
            scan(path, rendered)
        error = abs(image[t, j] - pilot[t, j])
        print(path, len(points), "bearings")
        for group, select in groups.items():
            p, q = observed[select], rendered[select]
            print(
                f"{group:16s} {len(p):7d}  Y MAE {error[select].mean():.3f}  "
                f"pulse MAE {abs(p-q).mean():.3f}  r {np.corrcoef(p, q)[0, 1]:.3f}  "
                f"mean pulse {p.mean():.2f} vs {q.mean():.2f}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pilot", type=Path)
    parser.add_argument("movies", type=Path, nargs="+")
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--scan", action="store_true")
    measure(parser.parse_args())
