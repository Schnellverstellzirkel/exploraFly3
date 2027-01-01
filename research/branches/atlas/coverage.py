"""Compare matched crown-flight RGBA sequences in display luma."""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np


# Native size, followed by (x, y, width, height) in the image.
VIEWS = {
    'quarry': ((940, 553), (465, 163, 305, 129)),
    'shore': ((940, 553), (3, 126, 157, 154)),
    'gully': ((345, 564), (47, 40, 151, 344)),
    'rim': ((816, 488), (350, 100, 310, 170)),
    'slope': ((832, 480), (422, 120, 353, 284)),
    'hoven': ((794, 723), (175, 200, 525, 350)),
    'valley': ((977, 729), (80, 150, 640, 440)),
}


def luma(path, view):
    (width, height), (x, y, w, h) = VIEWS[view]
    rgba = np.memmap(path, np.uint8, 'r').reshape(-1, height, width, 4)
    if len(rgba) < 2:
        raise ValueError(f'Need multiple frames in {path}')
    crop = rgba[:, y:y + h, x:x + w, :3].astype(np.float32)
    return .299 * crop[..., 0] + .587 * crop[..., 1] + .114 * crop[..., 2]


def backward(reference):
    # Use one set of flow fields from the supersampled sequence for all
    # comparisons. This keeps changes in the estimate out of the score.
    frames = reference.astype(np.uint8)
    yy, xx = np.mgrid[:frames.shape[1], :frames.shape[2]].astype(np.float32)
    for previous, current in zip(frames, frames[1:]):
        flow = cv.calcOpticalFlowFarneback(current, previous, None, .5, 3, 21, 4, 5, 1.1, 0)
        yield xx + flow[..., 0], yy + flow[..., 1]


def contrast(signal):
    return np.std([v - cv.GaussianBlur(v, (0, 0), 1.25) for v in signal])


def extrema(first):
    y = np.rint(first)
    centre = y[1:-1, 1:-1]
    adjacent = np.stack((y[:-2, 1:-1], y[2:, 1:-1], y[1:-1, :-2], y[1:-1, 2:]))
    dark = adjacent.min(axis=0) - centre
    bright = centre - adjacent.max(axis=0)
    return (dark > 16).mean() * 1000, (bright > 16).mean() * 1000


def compare(image, reference, flow):
    if image.shape != reference.shape:
        raise ValueError('Mismatched frame count')
    error = image - reference
    residual = []
    for i, (x, y) in enumerate(flow):
        prediction = cv.remap(error[i], x, y, cv.INTER_CUBIC, borderMode=cv.BORDER_REFLECT_101)
        residual.append((error[i + 1] - prediction)[5:-5, 5:-5])
    return (error.mean(), error.std(), (np.abs(error) > 24).mean() * 100,
            np.std(residual), contrast(image) / contrast(reference), *extrema(image[0]))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('view', choices=VIEWS)
    parser.add_argument('reference', type=Path, help='grid4 recording of the baseline')
    parser.add_argument('samples', type=Path, nargs='+')
    args = parser.parse_args()
    cv.setNumThreads(1)
    base = luma(args.reference, args.view)
    motion = list(backward(base))
    print('bias  sigma  over24%  motion  contrast_ratio  dark/1000  bright/1000  source')
    for sample in args.samples:
        values = compare(luma(sample, args.view), base, motion)
        print(*(f'{v:.2f}' for v in values), sample)
