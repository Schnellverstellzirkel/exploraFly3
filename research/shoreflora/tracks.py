"""Measure symmetric four-metre parallax on the low fly-by, at native 1080p."""
import sys

import cv2 as cv
import numpy as np


def read(index):
    image = cv.imread(f"{sys.argv[1]}-f{index}.png", cv.IMREAD_GRAYSCALE)
    if image is None or image.shape != (1080, 1920):
        raise ValueError("Expected a 1920 × 1080 frame")
    return image


def track(name, x0, y0, x1, y1):
    rows = []
    for y in range(y0, y1, 21):
        for x in range(x0, x1, 21):
            patch = middle[y - 10:y + 11, x - 10:x + 11]
            if patch.std() < 7:
                continue
            shifts = []
            # The camera travels parallel to its right axis. Leave two
            # rows either side for temporal jitter and raster rounding.
            for picture, start in ((first, x), (last, x - 350)):
                window = picture[y - 12:y + 13, start - 10:start + 361]
                score = cv.matchTemplate(window, patch, cv.TM_CCOEFF_NORMED)
                _, value, _, (dx, _) = cv.minMaxLoc(score)
                if value < .86:
                    break
                shifts.append(abs(start + dx - x))
            if len(shifts) == 2 and abs(shifts[0] - shifts[1]) <= 2:
                rows.append(sum(shifts) / 2)
    if not rows:
        raise ValueError(f"No consistent matches for {name}")
    print(f"{name} {len(rows)} tracks, median {np.median(rows):.1f} px")


cv.setNumThreads(1)
first, middle, last = map(read, (5, 10, 15))
track("Bank", 775, 490, 1380, 633)
track("Trunks", 460, 75, 1410, 292)
