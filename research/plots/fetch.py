#!/usr/bin/env python3
"""Read just the 2 × 1 Sentinel COG tiles intersecting the lidar square.

Use the same acquisition as the land survey, plus visible and near
infrared bands from two more passes along the same orbit.
Downloaded ranges live in the private plots cache. See README for credits.
"""
from pathlib import Path
import runpy

root = Path(__file__).resolve().parents[2]
folder = root / ".cache/plots"
folder.mkdir(parents=True, exist_ok=True)
partial = runpy.run_path(str(root / "tools/sentinel"))["partial"]
partial.__globals__["folder"] = folder
partial("S2A_32VLP_20180726_1_L2A", "B02", (8, 4, 9, 6))
for scene in ("S2A_32VLP_20180606_1_L2A", "S2B_32VLP_20180701_1_L2A"):
    for band in ("B02", "B03", "B04", "B08"):
        partial(scene, band, (8, 4, 9, 6))
