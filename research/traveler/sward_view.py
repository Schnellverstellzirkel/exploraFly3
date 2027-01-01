"""Compare nadir traveler-probe views with the aerial survey on a runway-aligned grid."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from aggregate import local_surface
from sward import ground, ortho


def measure(tile, station, views):
    x, y = np.meshgrid(np.arange(-138, 138, .5), np.arange(station + 99, station - 99, -.5))
    field, avg = ground("assets/kerrville.ground.zst", x, y)
    rgbir = ortho(tile, x, y)
    mask = (field[:, :, 2] < .03) & (avg[:, :, 2] < .06) & (field[:, :, 3] > .95)
    mask &= (field[:, :, 1] > .28) & (rgbir[:, :, 3] > 35) & (abs(x) > 19)
    mask = cv.erode(mask.astype("u1"), np.ones((9, 9), "u1")).astype(bool)
    spread = (field[:, :, :2] - avg[:, :, :2]) * [20., 6.]
    broken = np.sum(spread**2, axis=2) > .5

    # Free camera 271 m above the strip at 51 degrees vertical FOV.
    h = local_surface()
    focal = 540 / np.tan(np.deg2rad(25.5))
    pitch = focal / (h(0., station) + 271 - h(x, y))
    u = np.float32(959.5 + x * pitch)
    v = np.float32(539.5 - (y - station) * pitch)
    luma = np.array([[.2126, .7152, .0722]], dtype="f")
    sources = {"NAIP": cv.transform(rgbir[:, :, :3], luma)}
    for path in views:
        image = cv.imread(str(path))
        if image is None or image.shape != (1080, 1920, 3):
            raise ValueError(f"Expected a 1920 × 1080 probe at {path}")
        gray = cv.transform(image.astype("f"), luma[:, ::-1])
        blurred = cv.GaussianBlur(gray, (0, 0), .32 * focal / 271)
        sources[str(path)] = cv.remap(blurred, u, v, cv.INTER_CUBIC)

    print("group source samples relative-SD-percent correlations-along-and-across-1m")
    for group, valid in (("all", mask), ("broken", mask & broken)):
        if valid.sum() < 100:
            raise ValueError(f"Too few valid {group} samples at {station} m")
        for name, image in sources.items():
            residual = image - cv.GaussianBlur(image, (0, 0), 4.)
            signal = np.clip(residual, *np.percentile(residual[valid], [1, 99]))
            correlations = []
            for axis in (0, 1):
                a = np.moveaxis(signal, axis, 0)
                ok = np.moveaxis(valid, axis, 0)
                pairs = ok[2:] & ok[:-2]
                correlations.append(np.corrcoef(a[2:][pairs], a[:-2][pairs])[0, 1])
            ratio = 100 * signal[valid].std() / image[valid].mean()
            print(group, name, valid.sum(), round(ratio, 2), *np.round(correlations, 3))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tile", type=Path)
    parser.add_argument("station", type=float, help="Distance from the threshold in metres")
    parser.add_argument("views", type=Path, nargs="+")
    args = parser.parse_args()
    cv.setNumThreads(1)
    measure(args.tile, args.station, args.views)
