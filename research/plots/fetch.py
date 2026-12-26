#!/usr/bin/env python3
"""Verify the two 1024 × 1024 COG tiles intersecting the lidar square.

Reuse the land survey cache where available. Retrieve only the missing
ranges in a separate sparse file. No fully populated scene is required.
See README for credits.
"""
from contextlib import redirect_stdout
import hashlib
from pathlib import Path
import runpy
import sys

import tifffile

root = Path(__file__).resolve().parents[2]
folder = root / ".cache/plots"
folder.mkdir(parents=True, exist_ok=True)
partial = runpy.run_path(str(root / "tools/sentinel"))["partial"]
# The helper lives in a private module dictionary created by run_path.
partial.__globals__["folder"] = folder


def tiles(path):
    digest = hashlib.sha256()
    with tifffile.TiffFile(path) as tif, path.open("rb") as data:
        page = tif.pages[0]
        if (page.shape != (10980, 10980) or page.tilewidth != 1024 or
                page.tilelength != 1024 or page.tags[33922].value[3:5] != (300000, 6900000) or
                page.tags[33550].value[:2] != (10, 10) or
                page.geotiff_tags["ProjectedCSTypeGeoKey"] != 32632):
            raise ValueError(f"{path} requires a 10 m 32VLP grid")
        for y in (4, 5):
            tile = 11 * y + 8
            data.seek(page.dataoffsets[tile])
            chunk = data.read(page.databytecounts[tile])
            if len(chunk) != page.databytecounts[tile] or not any(chunk):
                raise ValueError(f"Missing tile {tile} in {path}")
            digest.update(chunk)
    return digest.hexdigest()


for scene in ("S2A_32VLP_20180606_1_L2A", "S2B_32VLP_20180701_1_L2A", "S2A_32VLP_20180726_1_L2A"):
    for band in ("B02", "B03", "B04", "B08"):
        name = f"{scene}-{band}.tif"
        local, shared = folder / name, root / ".cache/sentinel" / name
        if not local.exists() and shared.exists():
            # A sparse cache entry for another area may have both a valid
            # TIFF header and holes where the field survey needs samples.
            try:
                print(tiles(shared), name)
                continue
            except (OSError, ValueError, KeyError) as error:
                print(error, file=sys.stderr)
        if not local.exists():
            with redirect_stdout(sys.stderr):
                partial(scene, band, (8, 4, 9, 6))
        print(tiles(local), name)
