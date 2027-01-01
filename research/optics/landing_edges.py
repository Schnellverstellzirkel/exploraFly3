"""Cross-camera slanted-edge test on local wearable films.

Compare native *distributions* of dark-to-bright profiles, classified by
the brighter plateau, jump size and sign of the edge's radial component.
No shared field of view, position of a post or material identity is assumed.
"""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.optics import chromatic, edge_motion
from research.traveler import compare


def levels(_x, _y, _sign, lo, hi, _vertical):
    # Exclude clipped plateaus. edge_motion.transverse also requires a
    # jump above 42 codes, a dark side below 145 and two quiet plateaus.
    valid = (lo >= 24) & (hi <= 230)
    return np.stack([valid & band & step
                     for band in [hi < 145, (hi >= 145) & (hi < 190), hi >= 190]
                     for step in [hi - lo < 95, hi - lo >= 95]], axis=1)


def film(name, path):
    # Keep only live image in the Waco's portrait inset. Exclude hands
    # below the captain's panel and match the usual Kerrville exclusions.
    start, count, size = {
        "captain": (0, 576, (1080, 1920)),
        "waco": (14, 1800, (1920, 1080)),
        "kerrville": (118, 930, None),
        "fjord": (0, 54, None),
        "game": (0, 930, None),
    }[name]
    masks = [cv.erode(compare.support(i), np.ones((11, 11), np.uint8)) for i in [135, 0]]
    plain = np.full((size or (1920, 1080))[::-1], 255, np.uint8)
    if name == "captain":
        plain[1430:] = 0
    if name == "waco":
        plain = plain[:, 564:1356]
    for index, frame in enumerate(chromatic.frames(path, start, count, size)):
        if name == "waco":
            y, u, v = frame
            frame = y[:, 564:1356], u[:, 282:678], v[:, 282:678]
        yield frame, masks[index < 135] if name in ("kerrville", "game") else plain


def gather(name, path):
    records = []
    previous = [None, None]
    for i, (frame, mask) in enumerate(film(name, path)):
        height, width = mask.shape
        for vertical in [True, False]:
            batch = edge_motion.transverse(frame, mask, i, vertical, classify=levels)
            before = previous[vertical]
            if batch is None:
                previous[vertical] = None
                continue
            group, position, stats, curves = batch
            t, h, sign, slope = position.T
            dt, dh = (width, height) if vertical else (height, width)
            radial = sign * (h - dh/2 - slope * (t - dt/2)) / np.hypot(slope, 1)
            radial /= .5 * np.hypot(width, height)
            # Ignore tangential edges and steps with other major structures
            # inside the measurement window. Keep modest over/undershoot.
            y = curves[:, :, 0]
            ok = (abs(radial) >= .15) & (abs(y[:, 0]) < .17) & (abs(y[:, -1] - 1) < .17)
            ok &= (y.min(axis=1) > -.4) & (y.max(axis=1) < 1.42)
            # Require one dominant transition around the fitted centre.
            ok &= y[:, 19] - y[:, 13] > .42  # ±1.5 px
            keys = 2 * group[ok] + (radial[ok] > 0)
            batch = keys, position[ok], stats[ok], curves[ok]
            previous[vertical] = batch
            motion = edge_motion.adjacent(batch, before)
            records.append((keys, np.c_[stats[ok], motion], curves[ok]))
    if not any(len(k) for k, _, _ in records):
        raise ValueError(f"No usable edges in {path}")
    return tuple(np.concatenate(a) for a in zip(*records, strict=True))


def profiles(name, path):
    keys, metrics, samples = gather(name, path)
    result = {}
    print(path, "   scans  width    min    max   B-Y    R-Y   Ysd  Δslow   Δmove")
    for key in range(12):
        use = keys == key
        if use.sum() < 80:
            continue
        p = np.median(samples[use], axis=0)
        y = p[:, 0]
        a, b = np.interp([.2, .8], np.maximum.accumulate(y), edge_motion.DISTANCE)
        chroma = p[8:25, 1:].mean(axis=0)
        _, sd, contrast, speed, _, change = metrics[use].T
        values = [b-a, y[:16].min(), y[16:].max(), *chroma, np.median(sd)]
        for moving in [speed < 1, speed > 3]:
            values.append(100*np.median(change[moving]) if moving.sum() >= 20 else np.nan)
        label = ("low", "mid", "high")[key//4] + ("+", "++")[key//2 % 2] + ("in", "out")[key % 2]
        line = " ".join(f"{n:6.3f}" if np.isfinite(n) else "     -" for n in values)
        print(f"{label:13} {use.sum():6d}", line)
        result[key] = (p, np.median(contrast))
    return result


def compare_profiles(reference, games):
    shared = sorted(set(reference).intersection(*games))
    if not shared:
        print("No common bins")
        return
    print("Y, B-Y, R-Y errors over bins", shared)
    for game in games:
        errors = []
        for key in shared:
            p, step = reference[key]
            errors.append(np.mean(abs(p - game[key][0]), axis=0) * [step, 1., 1.])
        print(np.round(np.mean(errors, axis=0), 3))


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--captain", type=Path)
    parser.add_argument("--waco", type=Path)
    parser.add_argument("--kerrville", type=Path)
    parser.add_argument("--fjord", action="store_true", help="use 54-frame route movies")
    parser.add_argument("games", type=Path, nargs="+")
    args = parser.parse_args()
    films = [profiles("fjord" if args.fjord else "game", path) for path in args.games]
    for camera in ("captain", "waco", "kerrville"):
        source = getattr(args, camera)
        if source:
            compare_profiles(profiles(camera, source), films)
