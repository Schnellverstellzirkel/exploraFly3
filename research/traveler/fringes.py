"""Count violet excursions in native frames on the same visible cabin regions.

Run from the project root with the labels from survey-gaps. The classification
is a diagnostic on decoded video. It supplies no data to either camera.
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

import compare
import gaps


GROUPS = {
    "upper": ("seal", "compass"),
    "receiver": ("receiver",),
    "lower": ("lip", "panel"),
    "joint": ("cowl-joint",),
}


def frame_counts(frame, labels, mask):
    # Positive excursions only. Saturated uint8 subtracts and doubling are
    # exact for these three thresholds. The coefficient gives red half the
    # required blue excursion, counting violet and excluding pure blue.
    b, g, r = cv.split(frame)
    red = cv.subtract(r, g)
    score = cv.min(cv.subtract(b, g), cv.add(red, red))
    active = cv.findNonZero(cv.bitwise_and(cv.compare(score, 25, cv.CMP_GT), mask))
    if active is None:
        return np.zeros((len(gaps.PARTS), 3), dtype=np.int64)
    x, y = active[:, 0].T
    n = len(gaps.PARTS)
    kinds = labels[y // 4, x // 4] % n
    signal = score[y, x]
    return np.column_stack(
        [np.bincount(kinds[signal > threshold], minlength=n) for threshold in (25, 50, 80)]
    )


def summarize(stats, keep):
    print(f"{keep.sum()} frames      pixels/frame >25    >50    >80     |change >50|")
    paired = keep[:-1] & keep[1:]
    for label, names in {"all": gaps.PARTS, **GROUPS}.items():
        counts = stats[:, [gaps.PARTS.index(name) for name in names]].sum(axis=1)
        change = np.abs(np.diff(counts[:, 1]))[paired].mean()
        low, medium, high = counts[keep].mean(axis=0)
        print(f"{label:16s} {low:12.1f} {medium:7.1f} {high:6.1f} {change:12.1f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("classes", type=Path)
    parser.add_argument("pilot", type=Path)
    parser.add_argument("renders", type=Path, nargs="+")
    args = parser.parse_args()
    cv.setNumThreads(1)
    shape = (compare.FRAMES, compare.HEIGHT // 4, compare.WIDTH // 4)
    labels = np.memmap(args.classes, np.uint8, "r", shape=shape)
    masks = [compare.support(135), compare.support(0)]
    idx = np.arange(compare.FRAMES)
    for path in [args.pilot, *args.renders]:
        frames = compare.film(path, 118 if path == args.pilot else 0)
        counts = np.stack(
            [frame_counts(image, labels[i], masks[i < 135]) for i, image in enumerate(frames)]
        )
        print(path)
        summarize(counts, idx >= 0)
        summarize(counts, idx // 30 % 3 == 1)


if __name__ == "__main__":
    main()
