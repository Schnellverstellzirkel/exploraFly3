"""Measure the contrast profile of an upper windshield seal against daylight.

Use 1080p screenshots named fNNN.png as in research/traveler/compare.py.
This is a local imaging diagnostic. Never use these edge positions to warp
or register frames for the full-frame comparison.
"""
import argparse
from pathlib import Path
import cv2
import numpy as np


def profiles(frame):
    if frame.shape != (1080, 1920, 3):
        raise ValueError("Expected 1920x1080 BGR frame")
    # Vertical scans within the arch. The crop avoids the title, compass
    # and direct sun. Anchor each scan to its largest positive derivative.
    y = cv2.transform(frame[:590, 615:1416].astype(np.float32),
                      np.array([[.0722, .7152, .2126]], np.float32))
    x = np.arange(y.shape[1])
    edge = 22 + np.diff(y, axis=0)[22:-22].argmax(axis=0)
    line = y[edge[:, None] + np.arange(-19, 20), x[:, None]]
    lo = np.median(line[:, :9], axis=1)
    hi = np.median(line[:, -9:], axis=1)
    keep = (hi - lo > 70) & (lo < 112) & (hi > 138)
    keep &= np.ptp(line[:, :9], axis=1) < 26
    keep &= np.ptp(line[:, -9:], axis=1) < 26
    return (line[keep] - lo[keep, None]) / (hi - lo)[keep, None]


def report(folder, seconds):
    parts = []
    for second in seconds:
        path = folder / f"f{second}.png"
        picture = cv2.imread(str(path))
        if picture is None:
            raise FileNotFoundError(path)
        parts.append(profiles(picture))
    values = np.concatenate(parts)
    if len(values) < 64:
        raise ValueError("No clear daylight edge in these frames")
    median = np.median(values, axis=0)
    print(f"{folder.name} {len(values)} scans, overshoot {100*(median[20:28].max()-1):.2f}%")
    print("  normalized step", np.round(median[14:26], 3))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    times = (126, 127, 129, 133, 135, 136, 138, 148) if args.check else (118, 124, 131, 134, 137, 142)
    cv2.setNumThreads(1)
    for folder in args.folders:
        report(folder, times)
