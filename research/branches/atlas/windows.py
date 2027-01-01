"""Compare Hoven native crops with the first frame from crown-flight."""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from coverage import VIEWS


ORIGIN = {'hoven': (0, 2250), 'valley': (970, 1640)}


def describe(pixels):
    rgb = pixels.astype(np.float32)
    weights = np.array([.2126, .7152, .0722])
    y = rgb @ weights
    c = y[1:-1, 1:-1]
    adjacent = np.stack((y[:-2, 1:-1], y[2:, 1:-1], y[1:-1, :-2], y[1:-1, 2:]))
    dark = (c < adjacent.min(axis=0) - 10.).mean() * 1000.
    bright = (c > adjacent.max(axis=0) + 10.).mean() * 1000.
    linear = np.where(rgb <= 10., rgb / 3294.6, ((rgb / 255. + .055) / 1.055)**2.4)
    stops = np.log2(np.maximum(1.e-4, linear @ weights))
    spread = np.diff(np.percentile(stops, (10, 90)))[0]
    green = np.diff(np.percentile(rgb[..., 1] - rgb[..., 0], (10, 90)))[0]
    residual = stops - cv.GaussianBlur(stops, (0, 0), 2.4)
    return y.mean(), y.std(), spread, green, residual.std(), dark, bright


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('view', choices=ORIGIN)
    parser.add_argument('photo', type=Path, help='Original 6497 × 2983 Oldedalen JPEG')
    parser.add_argument('runs', type=Path, nargs='+', help='Native .rgba recordings')
    args = parser.parse_args()
    photo = cv.imread(str(args.photo))
    if photo is None or photo.shape != (2983, 6497, 3):
        parser.error('Expected original 6497 × 2983 JPEG')
    (width, height), (x, y, w, h) = VIEWS[args.view]
    u, v = ORIGIN[args.view]

    def report(source, image):
        values = describe(image[y:y + h, x:x + w, :3])
        print(*(f'{v:.3f}' for v in values), source)

    print('meanY sigmaY stops G-R residual dark/1000 bright/1000 source')
    report(args.photo, photo[v:v + height, u:u + width, ::-1])
    for path in args.runs:
        frames = np.memmap(path, np.uint8, 'r').reshape(-1, height, width, 4)
        report(path, frames[0])


if __name__ == '__main__':
    main()
