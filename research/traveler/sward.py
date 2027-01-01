"""Measure grass correlation lengths from an independent four-band NAIP survey."""

import argparse
import struct
import subprocess
from pathlib import Path

import cv2 as cv
import numpy as np
import tifffile
from kerdata import across, along, start


def ortho(tile, x, y):
    with tifffile.TiffFile(tile) as f:
        page = f.pages[0]
        tags = page.geotiff_tags
        if tags["ProjectedCSTypeGeoKey"] != 26914 or page.shape[-1] != 4:
            raise ValueError("Expected NAD83 UTM 14N RGBIR")
        x0, y0 = tags["ModelTiepoint"][-3:-1]
        dx, dy = tags["ModelPixelScale"][:2]
        channels = page.asarray(maxworkers=2)
    u = (start[0] - x0 + x * across[0] + y * along[0]) / dx - 0.5
    v = (y0 - start[1] - x * across[1] - y * along[1]) / dy - 0.5
    return cv.remap(channels, u.astype("f"), v.astype("f"), cv.INTER_CUBIC).astype("f")


def ground(path, x, y):
    raw = subprocess.check_output(["zstd", "-qdc", path])
    magic, near, far, size = struct.unpack_from("<8sIII", raw)
    if magic != b"EFKERR02" or size != 2048:
        raise ValueError("Expected 2 m KERV ground survey")
    west, east, south, north = struct.unpack_from("<4f", raw, 72)
    pos = 96 + 2 * (near**2 + far**2)
    delta = np.frombuffer(raw, np.uint8, 4 * size**2, pos).reshape(4, size, size)
    fields = delta.cumsum(axis=1, dtype=np.uint8).transpose(1, 2, 0).copy()
    uv = np.stack(((x - west) / (east - west), (y - south) / (north - south)), axis=-1)

    def sample(n):
        grid = cv.resize(fields, (n, n), interpolation=cv.INTER_AREA)
        return cv.remap(grid, (uv * n - 0.5).astype("f"), None, cv.INTER_LINEAR) / 255.0

    return sample(size), sample(size // 4)


def measure(tile, surface):
    x, y = np.meshgrid(np.arange(-140, 140, 0.5), np.arange(1100, -104, -0.5))
    rgbir = ortho(tile, x, y)
    base, avg = ground(surface, x, y)
    r, g, b, ir = np.moveaxis(rgbir, 2, 0)
    # Exclude mineral surfaces, low sky access, water and missing imaging.
    valid = (base[:, :, 2] < 0.03) & (avg[:, :, 2] < 0.06) & (base[:, :, 3] > 0.95)
    valid &= (ir > 30) & (base[:, :, 1] > 0.28)
    valid = cv.erode(valid.astype("u1"), np.ones((9, 9), "u1")).astype(bool)
    delta = (base[:, :, :2] - avg[:, :, :2]) * [20.0, 6.0]
    q = np.sum(delta**2, axis=2)
    luma = 0.2126 * r + 0.7152 * g + 0.0722 * b
    ndvi = (ir - r) / (1.0 + ir + r)
    groups = (("all", valid), ("uniform", valid & (q < 0.04)), ("broken", valid & (q > 0.5)))
    print("band group samples stddev correlation at 1 m along and across")
    for band, image in (("luma", luma), ("NDVI", ndvi)):
        detail = image - cv.GaussianBlur(image, (0, 0), 4.0)
        for group, mask in groups:
            selected = detail[mask]
            if len(selected) < 100:
                raise ValueError(f"{group} has insufficient valid grass coverage")
            signal = np.clip(detail, *np.percentile(selected, [1, 99]))
            coefficient = []
            for axis in (0, 1):
                f = np.moveaxis(signal, axis, 0)
                m = np.moveaxis(mask, axis, 0)
                pairs = m[:-2] & m[2:]
                coefficient.append(np.corrcoef(f[:-2][pairs], f[2:][pairs])[0, 1])
            print(band, group, mask.sum(), round(signal[mask].std(), 4), *np.round(coefficient, 3))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tile", type=Path)
    parser.add_argument("--ground", type=Path, default=Path("assets/kerrville.ground.zst"))
    args = parser.parse_args()
    cv.setNumThreads(1)
    measure(args.tile, args.ground)
