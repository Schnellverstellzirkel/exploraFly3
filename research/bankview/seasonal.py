"""Numerical Sentinel-2 L2A samples in 32VMP for the banked mountain comparison.

The optional fetch stage reads a small area of each source, without photo input.
Contains modified Copernicus Sentinel data 2018, 2020, 2021 and 2023.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import numpy as np
from scipy import ndimage
import tifffile

from fetch import CURL, DEST


SEASON = DEST.parent / "season"
SCENES = ("S2B_32VMP_20180608_1_L2A", "S2B_32VMP_20180701_1_L2A", "S2A_32VMP_20180726_1_L2A",
          "S2A_32VMP_20200625_1_L2A", "S2A_32VMP_20200725_1_L2A", "S2B_32VMP_20210702_1_L2A",
          "S2A_32VMP_20230610_0_L2A")
STAC = "https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/"
NAME = {"B03": "green", "B11": "swir16", "SCL": "scl"}


def metadata(scene, download=False):
    path = SEASON / (scene + ".json")
    if download and not path.exists():
        part = path.with_suffix(".part")
        subprocess.run([*CURL, "--max-filesize", "500000", STAC + scene, "-o", part], check=True)
        part.replace(path)
    data = json.loads(path.read_text())
    if data["id"] != scene or not data["properties"]["earthsearch:boa_offset_applied"]:
        raise ValueError(f"Unexpected offset in {scene}")
    return data


def filename(scene, band):
    name = f"{scene}-{band}.tif"
    for folder in (DEST, Path(".cache/geology/snow"), SEASON):
        path = folder / name
        if path.exists():
            return path
    return path


def tiles(p):
    # E410200 to E430680 and N6879520 to N6900000, all native resolutions.
    pitch = 109800 // p.shape[0]
    side = p.tilewidth * pitch
    if (p.tilewidth != p.tilelength or list(p.tags[33922].value[3:5]) != [399960, 6900000]
            or side not in (10240, 20480)):
        raise ValueError("Unexpected grid registration")
    stride = (p.shape[1] + p.tilewidth - 1) // p.tilewidth
    first = 10240 // side
    last = (30720 + side - 1) // side
    for j in range(20480 // side):
        yield j, first, last, stride


def fetch(scene, band):
    url = metadata(scene, True)["assets"][NAME[band]]["href"]
    if not url.startswith("https://sentinel-cogs.s3.us-west-2.amazonaws.com/"):
        raise ValueError("Unrecognised COG host")
    path = filename(scene, band)
    if path.exists():
        return
    part = path.with_suffix(".part")

    def interval(start, stop):
        data = subprocess.check_output([*CURL, "--max-filesize", str(stop-start), "--range",
                                        f"{start}-{stop-1}", url])
        if len(data) != stop - start:
            raise OSError("Truncated interval")
        return data

    part.write_bytes(interval(0, 32768))
    with tifffile.TiffFile(part) as f:
        p = f.pages[0]
        offsets, counts = p.dataoffsets, p.databytecounts
        sections = list(tiles(p))
    with part.open("r+b") as output:
        output.truncate(offsets[-1] + counts[-1])
        for j, first, last, stride in sections:
            lo, hi = j*stride + first, j*stride + last - 1
            start = offsets[lo]
            output.seek(start)
            output.write(interval(start, offsets[hi] + counts[hi]))
    part.replace(path)


def load(scene, band):
    path = filename(scene, band)
    with tifffile.TiffFile(path) as f:
        p = f.pages[0]
        pitch = 109800 // p.shape[0]
        side = p.tilewidth
        for j, first, last, stride in tiles(p):
            if j == 0:
                field = np.zeros((20480 // pitch, (last-first)*side), dtype=p.dtype)
            for i in range(first, last):
                index = j*stride + i
                f.filehandle.seek(p.dataoffsets[index])
                block = f.filehandle.read(p.databytecounts[index])
                data = p.decode(block, index)[0].reshape(side, side)
                field[j*side:(j+1)*side, (i-first)*side:(i+1-first)*side] = data
    return field, pitch, 399960 + first*side*pitch


def sample(scene, band, east, north):
    field, pitch, west = load(scene, band)
    ij = ((6900000 - north)/pitch - .5, (east - west)/pitch - .5)
    return ndimage.map_coordinates(field, ij, order=0 if band == "SCL" else 1,
                                   cval=np.nan, output=np.float32)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch", action="store_true", help="retrieve missing COG ranges")
    args = parser.parse_args()
    SEASON.mkdir(exist_ok=True, parents=True)
    for name in SCENES:
        for code in NAME:
            if args.fetch:
                fetch(name, code)
            field, _, _ = load(name, code)
            print(hashlib.sha256(field.tobytes()).hexdigest(), name + "-" + code, flush=True)
