"""Measure short 30 Hz bursts of field texture without storing movie frames.

Run python3 -m research.traveler.field_motion reference.mp4 before.mp4 after.mp4
from the repository root. Supply the original pilot video and complete 31 s
Kerrville game exports, or shorter exports with --start and --seconds.
Only the diagnostic code knows the framing.
"""
from argparse import ArgumentParser
from pathlib import Path
import cv2 as cv
import numpy as np

from research.optics.delivery import BURST, Y709, check_size, decode
from research.traveler.compare import FIT

# Reference second, left, top, width, height. Coordinates refer to the first
# frame. Keep the crops fixed in sensor space as the landscape moves through
# them. Include the existing delivery.py texture check at 131 s.
CROPS = {
    "groves": (118, 348, 659, 192, 64),
    "ridge": (124, 1605, 516, 144, 40),
    "field": (127, 993, 536, 196, 128),
    "short final": (129, 1102, 619, 196, 128),
    "cut turf": (131, 1515, 595, 202, 158),
    "threshold": (133, 1716, 768, 144, 80),
    "shoulder": (134, 1740, 736, 144, 80),
    "roll": (136, 1741, 676, 120, 52),
    "rollout": (137, 1761, 684, 120, 52),
    "tree line": (142, 353, 693, 144, 40),
}


def sample(movie, second, box):
    x, y, w, h = box
    return np.stack([cv.transform(image[y:y+h, x:x+w].astype(np.float32), Y709)
                     for image in decode(movie, second, BURST, source=True)])


def metrics(y, ref):
    fine = y - np.stack([cv.GaussianBlur(image, (0, 0), 1.) for image in y])
    change = np.diff(y, axis=0)
    error = change - np.diff(ref, axis=0)
    return (np.median(y), np.median(fine.std(axis=(1, 2))), np.mean(np.abs(change)),
            np.mean(np.abs(error)))


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path, nargs="+")
    parser.add_argument("--start", type=int, default=0, help="first game second in the exports")
    parser.add_argument("--seconds", type=int, default=31, help="duration of each game export")
    args = parser.parse_args()
    if args.start < 0 or args.seconds < 1 or args.start + args.seconds > 31:
        parser.error("Choose a segment within the 31-second approach")
    movies = [args.reference, *args.game]
    for path in movies:
        check_size(path)
    print("Crops by cohort, with columns in this order")
    print("  ".join(path.name for path in movies))
    print("Each group gives median Y, fine SD, frame change and temporal error")
    for name, (second, *box) in CROPS.items():
        start = second - 118 - args.start
        if start < 0 or start >= args.seconds:
            continue
        ref = sample(args.reference, second, box)
        print(f"{'fit' if second in FIT else 'check':5} {name:13}", end="")
        for path in movies:
            y = ref if path == args.reference else sample(path, start, box)
            print("  " + " ".join(f"{v:5.2f}" for v in metrics(y, ref)), end="")
        print()
