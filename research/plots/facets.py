#!/usr/bin/env python3
"""Measure unchanged display pixels in the Olden field inspection windows."""
from pathlib import Path
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "matching"))
from texture import statistics


def compare(paths):
    images = []
    for path in paths:
        with Image.open(path) as source:
            if source.size != (1280, 786):
                raise ValueError(f"{path} requires a 1280 × 786 registered frame")
            images.append((path.name, np.asarray(source)))

    print("Display RGB, luma standard deviation, Gaussian residual RMS at 1/2/4 px")
    for x, y, w, h in ((168, 583, 300, 188), (323, 682, 55, 30),
                       (296, 624, 34, 15), (371, 625, 35, 32)):
        print(f"x{x} y{y} {w} × {h}")
        for name, image in images:
            mean, std, rms = statistics(image[y:y+h, x:x+w])
            print(name, mean.round(2), round(std, 2), rms[:3].round(3))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("usage: facets.py FRAME.png ...")
    ref = "1000154371.jpg"
    photo = next(Path(".codex-attachments").glob("**/" + ref), Path("work") / ref)
    compare([photo, *map(Path, sys.argv[1:])])
