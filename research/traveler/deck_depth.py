"""Use the propeller shadow as an independent depth cue on the felt.

Run as python3 -m research.traveler.deck_depth pilot.mp4 classes.bin
    old-survey-receivers new-survey-receivers [old.mp4 new.mp4]

Both probes need --felt. Freeze the sample bearings and survey-gaps labels
on the old loft so neither geometry can improve by hiding difficult points.
"""

import argparse
import subprocess
from io import BytesIO

import cv2 as cv
import numpy as np
from scipy.interpolate import LinearNDInterpolator

from research.traveler import cabin, enamel, sunlight


def loft(probe):
    raw = subprocess.check_output([probe, "--felt"])
    data = np.loadtxt(BytesIO(raw), skiprows=4)
    if data.shape != (7 * 91, 5):
        raise ValueError("Expected the six-row Traveler mat")
    return data[np.lexsort((data[:, 0], data[:, 1])), 2:].reshape(7, 91, 3)


def bearings(plate):
    u = np.tile(np.arange(8, 74), 36)
    v = np.repeat(np.arange(36) / 6, 66)
    i = v.astype(int)
    p = plate[i, u] + (v - i)[:, None] * (plate[i + 1, u] - plate[i, u])
    return u / 90, v, p


def depth(plate, p):
    # Interpolate inverse depth on the nominal pinhole image. This is
    # an independent comparison, not a reconstruction of mesh topology.
    q = plate.reshape(-1, 3)
    inv = LinearNDInterpolator(q[:, ::2] / q[:, 1:2], 1 / q[:, 1])
    return 1 / inv(p[:, ::2] / p[:, 1:2])


def visible(s, path):
    labels = np.memmap(path, dtype="u1", mode="r", shape=(cabin.N, 270, 480))
    ok = np.empty_like(s.lookup, dtype=bool)
    for i, ids in enumerate(labels):
        y, x = np.divmod(s.lookup[i], 1920)
        felt = cv.erode((ids % 20 == 10).astype("u1"), np.ones((3, 3), "u1"))
        ok[i] = (s.lookup[i] >= 0) & (felt[y // 4, x // 4] != 0)
    return ok


def sweep(s, p, k, j, pulse):
    def sums(x):
        return np.bincount(j, weights=x, minlength=len(p))

    measured = np.clip(pulse, 0, 66)
    energy = sums(measured**2)
    light = np.array([-.34, .90, .39])
    rays = (s.to_cabin @ (light / np.linalg.norm(light)))[k]
    shaft = np.column_stack((s.right, s.up, -s.axis))
    direction = (p / p[:, 1:2]) @ shaft
    old = s.local
    offsets = np.arange(-120, 151, 5)
    scores = []
    for mm in offsets:
        s.local = old + .001 * mm * direction
        h = enamel.occultation(s, k, j, rays, .0093)
        scores.append(sums(measured * h) / np.sqrt(np.maximum(1, energy * sums(h * h))))
    s.local = old
    best = offsets[np.argmax(scores, axis=0)]
    ok = (np.max(scores, axis=0) > .50) & (sums(measured > 15) >= 5)
    return best, ok & (best > offsets[0]) & (best < offsets[-1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pilot")
    parser.add_argument("classes")
    parser.add_argument("base")
    parser.add_argument("trial")
    parser.add_argument("render", nargs="*")
    args = parser.parse_args()
    initial = loft(args.base)
    u, v, p = bearings(initial)
    advance = 1000 * (depth(loft(args.trial), p) - depth(initial, p))
    s = sunlight.Survey(args.base, p)
    valid = visible(s, args.classes)
    pilot = s.sample(args.pilot, 118)
    movies = [s.sample(name, 0) for name in args.render]
    frames, sites, held = sunlight.samples(s, pilot)
    for test in (False, True):
        select = (held == test) & valid[frames, sites]
        k, j = frames[select], sites[select]
        dark = sunlight.pulse(pilot)[k, j]
        best, ok = sweep(s, p, k, j, dark)
        # Exclude the poorly observed cut edge and the rise at the brow.
        check = ok & np.isfinite(advance) & (v >= 1 / 3) & (v < 2.8)
        print("held" if test else "fit", "samples", len(k), "accepted rays", np.sum(ok))
        for left, right in [(.25, .35), (.35, .45), (.45, .55), (.55, .65), (.25, .65)]:
            mask = check & (u >= left) & (u < right)
            if mask.any():
                mae = np.mean(abs(best[mask]))
                revised = np.mean(abs(best[mask] - advance[mask]))
                print(f"u {left:.2f}–{right:.2f} n {mask.sum()} MAE mm {mae:.2f} → {revised:.2f}")
        for path, movie in zip(args.render, movies):
            mask = check[j] & (u[j] >= .25) & (u[j] < .65)
            game = sunlight.pulse(movie)[k, j]
            correlation = np.corrcoef(dark[mask], game[mask])[0, 1]
            print(path, "pulse correlation", round(correlation, 4))


if __name__ == "__main__":
    main()
