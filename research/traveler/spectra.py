"""Register four-band USDA survey samples to the lidar measurement grid."""

import argparse
from pathlib import Path

import numpy as np
import tifffile
from kerdata import across, along, start
from returns import SOUTH, WEST, N
from scipy import ndimage as nd


def register(tile):
    with tifffile.TiffFile(tile) as f:
        p = f.pages[0]
        tags = p.geotiff_tags
        if tags["ProjectedCSTypeGeoKey"] != 26914 or len(p.shape) != 3 or p.shape[-1] != 4:
            raise ValueError("Expected NAD83 UTM 14N RGBIR")
        x0, y0 = tags["ModelTiepoint"][-3:-1]
        dx, dy = tags["ModelPixelScale"][:2]
        channels = p.asarray(maxworkers=2)
    values = np.empty((N, N, 4), np.uint8)
    for begin in range(0, N, 128):
        v, u = np.ogrid[begin : begin + 128, :N]
        x = WEST + u + 0.5
        y = SOUTH + v + 0.5
        i = (start[0] - x0 + x * across[0] + y * along[0]) / dx - 0.5
        j = (y0 - start[1] - x * across[1] - y * along[1]) / dy - 0.5
        for c in range(4):
            values[begin : begin + 128, :, c] = nd.map_coordinates(
                channels[:, :, c], (j, i), order=1
            )
    return values


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tile", type=Path)
    parser.add_argument("cache", type=Path)
    args = parser.parse_args()
    values = register(args.tile)
    np.save(args.cache / "spectra", values)
    print(f"{np.count_nonzero(values[:, :, 3])} measured cells")
