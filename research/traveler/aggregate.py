"""Measure pavement brightness, projected wheel-path contrast and motion in F4 exports."""

import argparse
from pathlib import Path
import struct
import subprocess

import cv2 as cv
import numpy as np

from research.traveler import compare


def local_surface():
    data = subprocess.check_output(["zstd", "-qdc", "assets/kerrville.ground.zst"])
    magic, side = struct.unpack_from("<8sI", data)
    if magic != b"EFKERR02" or side != 1856:
        raise ValueError("Expected the 2.5 m Kerrville surface")
    west, east, south, _, low, high = struct.unpack_from("<6f", data, 24)
    pitch = (east - west) / side
    grid = np.frombuffer(data, "<u2", offset=96, count=side**2).reshape(side, side)
    grid = grid.cumsum(axis=0, dtype=np.uint16).astype(np.float32) * ((high - low) / 65535) + low

    def height(x, y):
        # The metric domain includes half a texel beyond either sample centre.
        i = np.clip((x - west) / pitch - .5, 0, side - 2)
        j = np.clip((y - south) / pitch - .5, 0, side - 2)
        a, b = i.astype(int), j.astype(int)
        u, v = i - a, j - b
        near = grid[b, a] * (1 - u) + grid[b, a + 1] * u
        far = grid[b + 1, a] * (1 - u) + grid[b + 1, a + 1] * u
        return near * (1 - v) + far * v

    return height


def main_strip():
    data = subprocess.check_output(["zstd", "-qdc", "assets/kerrville.paint.zst"])
    magic, count = struct.unpack_from("<8sI", data)
    if magic != b"EFINK002":
        raise ValueError("Expected the two-runway marking survey")
    return np.frombuffer(data, "<f4", count=count * 6, offset=16).reshape(count, 6)


def paint_distance(spans, x, y):
    # Signed margin in metres from the nearest interpreted paint stroke.
    dist = np.full_like(y, 10.)
    low, high = y.min() - 1, y.max() + 1
    for a, b, left, right, end_l, end_r in spans:
        if b < low or a > high:
            continue
        near = (x > min(left, end_l) - 1) & (x < max(right, end_r) + 1)
        near &= (y > a - 1) & (y < b + 1)
        if near.any():
            u = np.clip((y[near] - a) / (b - a), 0, 1)
            l = left + u * (end_l - left) - x[near]
            r = x[near] - right - u * (end_r - right)
            edge = np.maximum(np.maximum(l, r), np.maximum(a - y[near], y[near] - b))
            dist[near] = np.minimum(dist[near], edge)
    return dist


def pavement(ids, pose, height, spans):
    # One native pixel per 4 x 4 group inside the front windscreen.
    v, u = np.divmod(ids, 480)
    u, v = u * 4 + 2, v * 4 + 2
    ax, az = (u + .5 - 960) / 1575, (540 - v - .5) / 1575
    h, p, b = pose[3:6]
    right = np.array([np.cos(h), -np.sin(h), 0.])
    forward = np.array([np.sin(h) * np.cos(p), np.cos(h) * np.cos(p), np.sin(p)])
    up = np.cross(right, forward)
    basis = np.array([right * np.cos(b) - up * np.sin(b), forward,
                      up * np.cos(b) + right * np.sin(b)])
    ray = np.column_stack([ax, np.ones_like(ax), az]) @ basis
    z = height(pose[0], max(0., pose[1]))
    for _ in range(6):
        distance = (z - pose[2]) / np.minimum(ray[:, 2], -.005)
        x = pose[0] + distance * ray[:, 0]
        y = pose[1] + distance * ray[:, 1]
        z = height(x, y)
    keep = (abs(x) < 15.10) & (y >= 0) & (y <= 1800) & (distance > 0)
    if not keep.any():
        return None

    # Project the tangent along the local runway grade at each intersection.
    x, y, u, v, ax, az = (a[keep] for a in (x, y, u, v, ax, az))
    grade = (height(x, y + 2.5) - height(x, y - 2.5)) / 5
    tangent = basis[:, 1:2] + basis[:, 2:] * grade
    i = tangent[0] - ax * tangent[1]
    j = az * tangent[1] - tangent[2]
    inv = 8 / np.maximum(np.hypot(i, j), 1.e-8)
    du = np.rint(i * inv).astype(int)
    dv = np.rint(j * inv).astype(int)
    dy = y - pose[1]
    bearing = np.rad2deg(np.arctan2(x - pose[0], dy))
    edge = paint_distance(spans, x, y)
    clear, paint = edge > .35, edge < -.11
    roll = clear & (dy < 85) & (y > 315)
    groups = {
        "strip": np.ones_like(x, bool),
        "clear": clear,
        "paint": paint,
        "aim": paint & (dy < 85) & (y > 315) & (abs(x) > 7),
        "dashes": paint & (dy < 85) & (y > 315) & (abs(x) < 1),
        "sunward": roll & (bearing < -9) & (abs(x) < 5),
        "outer": roll & (bearing < -9) & (abs(x) > 6),
        "opposite": roll & (bearing > 7) & (abs(x) < 5),
    }
    return ids[keep], u, v, du, dv, groups


def measure(reference, exports, classes, holdout):
    track = np.fromfile("assets/kerrville.track", "<f4").reshape(compare.FRAMES, 16)
    labels = np.memmap(classes, "u1", "r", shape=(compare.FRAMES, 270, 480))
    spans = main_strip()
    height = local_surface()
    weights = np.array([.0722, .7152, .2126], np.float32)
    intro = compare.support(0)[2::4, 2::4] != 0
    main = compare.support(135)[2::4, 2::4] != 0
    films = [compare.film(reference, 118)] + [compare.film(path, 0) for path in exports]
    prior = {}
    totals = {}
    for frame, images in enumerate(zip(*films, strict=True)):
        if holdout and frame % 30 not in (10, 11):
            prior.clear()
            continue
        valid = (labels[frame] == 3) & (intro if frame < 135 else main)
        # Keep a 12 px margin around the cabin, blade, boundaries and titles.
        valid = cv.erode(valid.astype(np.uint8), np.ones((7, 7), np.uint8), borderValue=0)
        result = pavement(np.flatnonzero(valid), track[frame], height, spans)
        if result is None:
            prior.clear()
            continue
        ids, u, v, du, dv, groups = result

        def colour(x, y):
            return np.stack([image[y, x] for image in images]).astype(np.float32)

        rgb = colour(u, v)
        error = abs(rgb - rgb[0]).mean(axis=2)
        y = rgb @ weights
        across = y - colour(u - dv, v + du) @ weights
        along = y - colour(u + du, v + dv) @ weights
        for name, mask in groups.items():
            total = totals.setdefault(name, np.zeros((7, len(films))))
            total[0] += mask.sum()
            total[1] += error[:, mask].sum(axis=1)
            total[2] += np.square(across[:, mask]).sum(axis=1)
            total[3] += np.square(along[:, mask]).sum(axis=1)
            current = ids[mask], y[:, mask]
            if name in prior:
                old_ids, old_y = prior[name]
                _, a, b = np.intersect1d(old_ids, current[0], assume_unique=True,
                                         return_indices=True)
                delta = current[1][:, b] - old_y[:, a]
                total[4] += a.size
                total[5] += abs(delta).sum(axis=1)
                total[6] += abs(delta - delta[0]).sum(axis=1)
            prior[name] = current

    print("Order within each group", reference, *exports)
    print("region     pixels      RGB MAE     RMS across     along     mean |delta|   delta MAE")
    for name, stats in totals.items():
        n, rgb, across, along, pairs, delta, residual = stats
        for i in range(len(films)):
            if n[i] == 0 or pairs[i] == 0:
                raise ValueError(f"No consecutive samples for {name}")
            print(f"{name:<9} {n[i]:8.0f} {rgb[i]/n[i]:10.3f} {np.sqrt(across[i]/n[i]):13.3f}"
                  f" {np.sqrt(along[i]/n[i]):10.3f} {delta[i]/pairs[i]:12.3f}"
                  f" {residual[i]/pairs[i]:12.3f}")


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("classes", type=Path, help="Output of build/survey-gaps")
    parser.add_argument("reference", type=Path)
    parser.add_argument("exports", type=Path, nargs="+")
    parser.add_argument("--holdout", action="store_true", help="Only frames 10 and 11 of each second")
    args = parser.parse_args()
    measure(args.reference, args.exports, args.classes, args.holdout)
