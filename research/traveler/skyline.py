"""Measure native KERV RGB and inter-frame luma residuals by apparent elevation."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import compare


def compare_horizon(source, recording, track):
    # The central 800 columns avoid the publisher graphics. Sample every
    # third pixel on the native grid. Never move a pixel to align features.
    poses = np.fromfile(track, "<f4").reshape(compare.FRAMES, 16)
    sample = np.s_[1:compare.HEIGHT:3, 580:1380:3]
    rows, cols = np.mgrid[sample].astype(np.float32)
    x = (cols + .5 - compare.WIDTH / 2) / 1575.
    y = (rows + .5 - compare.HEIGHT / 2) / 1575.
    scale = 1. / np.sqrt(1 + x * x + y * y)
    limits = np.array([-.75, 1.5, 6., 12.])
    elevation = np.sin(np.deg2rad(limits))
    weights = np.array([[.0722, .7152, .2126]], np.float32)
    sums = np.zeros((len(limits) - 1, 4))
    previous = None
    frames = zip(poses, compare.film(source, 118), compare.film(recording, 0), strict=True)
    for pose, real, game in frames:
        # Vertical component of the unit world ray for each delivered pixel.
        pitch, roll = pose[4:6]
        height = np.sin(pitch) - np.cos(pitch) * (np.sin(roll) * x + np.cos(roll) * y)
        sine = height * scale
        residual = game[sample].astype(np.float32) - real[sample]
        luma = cv.transform(residual, weights)
        rgb = np.abs(residual).mean(axis=-1)
        if previous is not None:
            temporal = np.abs(luma - previous[1])
        for i, (low, high) in enumerate(zip(elevation, elevation[1:])):
            visible = (sine >= low) & (sine < high)
            sums[i, 0] += rgb[visible].sum()
            sums[i, 1] += visible.sum()
            if previous is not None:
                both = visible & (previous[0] >= low) & (previous[0] < high)
                sums[i, 2] += temporal[both].sum()
                sums[i, 3] += both.sum()
        previous = sine, luma
    for lo, hi, (error, pixels, delta, pairs) in zip(limits, limits[1:], sums):
        print(f"{lo:6.2f} to {hi:5.2f} deg   {pixels:.0f} samples   RGB MAE {error/pixels:.3f}"
              f"   temporal Y MAE {delta/pairs:.3f}")


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("recording", type=Path)
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    args = parser.parse_args()
    compare_horizon(args.reference, args.recording, args.track)
