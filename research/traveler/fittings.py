"""Measure the four cabin fasteners over one or more native landing exports."""

import argparse
from pathlib import Path

import cabin
import compare
import cv2 as cv
import numpy as np
from header import mount, world
from scipy.spatial.transform import Rotation


def regions(track):
    # Freeze the support to the original survey marks. Project an 8 mm
    # radius there in both tests, including any shift of the new fittings.
    pose = np.fromfile(track, "<f4").astype(float).reshape(compare.FRAMES, 16)
    r = Rotation.from_rotvec(pose[:, 6:9]).as_matrix()
    p = (r @ world(mount).T).transpose(0, 2, 1) + pose[:, None, 9:12]
    scale = cabin.K[0, 0] / p[:, :, 2]
    q = cabin.K[:2, 2] + p[:, :, :2] * scale[:, :, None]
    return q + cabin.rolling_offset(q), 0.008 * scale


def measure(track, reference, game):
    xy, radii = regions(track)
    masks = [compare.support(135), compare.support(0)]
    stats = np.zeros((compare.FRAMES, len(mount), 5))
    previous = np.zeros((compare.HEIGHT, compare.WIDTH), np.float32)
    luma = np.array([[0.0722, 0.7152, 0.2126]], np.float32)
    streams = compare.film(reference, 118), compare.film(game, 0)
    for f, (ref, image) in enumerate(zip(*streams, strict=True)):
        current = np.full_like(previous, np.nan)
        mask = masks[f < 135]
        for j, ((x, y), r) in enumerate(zip(xy[f], radii[f], strict=True)):
            lo, top = np.maximum(0, np.floor([x - r, y - r])).astype(int)
            hi, bottom = np.minimum(mask.shape[::-1], np.ceil([x + r, y + r])).astype(
                int
            )
            if hi <= lo or bottom <= top:
                continue
            box = np.s_[top:bottom, lo:hi]
            v, u = np.ogrid[top:bottom, lo:hi]
            support = (u + 0.5 - x) ** 2 + (v + 0.5 - y) ** 2 < r * r
            support &= mask[box] != 0
            delta = cv.subtract(image[box], ref[box], dtype=cv.CV_32F)
            current[box][support] = cv.transform(delta, luma)[support]
            change = np.abs(current[box] - previous[box])
            rgb = delta[support]
            stats[f, j] = (
                len(rgb),
                np.abs(rgb).sum() / 3,
                (rgb * rgb).sum() / 3,
                np.isfinite(change).sum(),
                np.nansum(change),
            )
        previous = current
    stats[0, :, 3:] = 0
    return stats


def report(stats):
    frames = np.arange(len(stats))
    for name, take in (("all", frames >= 0), ("check", frames // 30 % 3 == 1)):
        group = stats.copy()
        group[~take] = 0
        group[~np.roll(take, 1), :, 3:] = 0
        totals = group.sum(0)
        for j, (n, mae, mse, pairs, delta) in enumerate(
            np.vstack((totals, totals.sum(0)))
        ):
            print(
                f"{name:5} {('port', '1', '2', '3', 'total')[j]:5} {int(n):9} pixels"
                f"  RGB MAE {mae / n:6.3f}  RMS {np.sqrt(mse / n):6.3f}"
                f"  temporal Y MAE {delta / pairs:6.3f}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("games", type=Path, nargs="+")
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    args = parser.parse_args()
    for game in args.games:
        print(game)
        report(measure(args.track, args.reference, game))
