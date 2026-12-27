"""Measure the straight shadow edge on the survey camera's storage wall."""

from argparse import ArgumentParser

import cv2
import numpy as np


def residual(path):
    image = cv2.imread(path)
    if image is None or image.shape[:2] != (720, 1280):
        raise ValueError(f"{path} requires a 1280 by 720 probe render")
    rows = image[410:550, :261].mean(axis=2)
    points = []
    for x, column in enumerate(rows.T):
        # Use local plateaux so a global exposure change does not move the edge.
        white = np.median(column[:10])
        dark = np.median(np.sort(column)[:9])
        if white - dark < 30:
            continue
        mid = (white + dark) / 2
        cross = np.flatnonzero(column < mid)
        if not len(cross) or not 1 < cross[0] <= 136:
            continue
        j = cross[0]
        points.append((x, j - (mid - column[j]) / (column[j - 1] - column[j])))
    if len(points) < 225:
        raise ValueError(f"No continuous wall edge in {path}")
    x, y = np.array(points).T
    line = np.polyval(np.polyfit(x, y, 1), x)
    return len(x), np.std(y - line), np.max(np.abs(y - line))


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("images", nargs="+")
    for path in parser.parse_args().images:
        n, rms, peak = residual(path)
        print(f"{path} {n} columns, RMS {rms:.3f} px, maximum {peak:.3f} px")
