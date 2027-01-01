"""Camera and scale checks for the Olden cliff. Run from the project root.

An optional photograph is used in this measurement only. See niches.md.
"""

import argparse
import itertools
import subprocess
from pathlib import Path

import cv2
import numpy as np
from scipy import ndimage as ndi

POSE = [
    "6768.94733",
    "18288.7968",
    "956.3880113881402",
    "178.95298",
    "-1.07343",
    "0.74079",
    "254.52186",
    "33.6710756",
    "2.327950031955757",
    "720",
    "168",
    "9.35",
    "620",
]
WIDTH, HEIGHT = int(POSE[9]), int(POSE[12])


def analyse(label, rgb, land, masks):
    y = rgb.astype(float) @ [0.213, 0.715, 0.072]
    layers = [y] + [ndi.gaussian_filter(y, i) for i in [1.0, 2.0, 4.0, 8.0, 16.0, 32.0]]
    for name, m in masks:
        if not m.any():
            raise ValueError(f"{name} has no receiver")
        band = [(a - b)[m].std() for a, b in itertools.pairwise(layers)]
        fields = [
            label,
            name,
            m.sum(),
            *np.round(np.percentile(y[m], [10, 50, 90]), 1),
            *np.round(band, 2),
        ]
        if land is not None:
            fields.append(round(float(land[m].mean()), 3))
        print(*fields)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument(
        "--capture", action="store_true", help="Render build/look and build/color-probe first."
    )
    parser.add_argument("--photo", type=Path, help="Local copy of the full May panorama")
    parser.add_argument(
        "--classify", type=Path, help="Use a fixed previous probe to compare the same rocks"
    )
    opt = parser.parse_args()
    base = str(opt.prefix)
    if opt.capture:
        opt.prefix.parent.mkdir(exist_ok=True, parents=True)
        subprocess.run(["build/look", base + "-display.png", *POSE, "assets/olden.efh"], check=True)
        subprocess.run(
            ["build/color-probe", "olden", base, "--material", "--stride", "1", "--look", *POSE],
            check=True,
        )

    def read(path):
        return np.memmap(path, dtype="<f4", mode="r").reshape(HEIGHT, WIDTH, 32)

    raw = read(base + ".f32")
    q = read(opt.classify) if opt.classify else raw
    valid = (q[:, :, 7] > 4600) & (q[:, :, 7] < 5340) & (q[:, :, 15] > 0.99) & (q[:, :, 28] < 0.1)
    up = q[:, :, 22]
    masks = [("wall", valid & (up < 0.35)), ("shelf", valid & (up >= 0.35) & (up < 0.78))]

    def image(p):
        a = cv2.imread(str(p))
        if a is None:
            raise OSError(f"Could not read {p}")
        return a[:, :, ::-1]

    print("image class pixels p10 p50 p90 0-1 1-2 2-4 4-8 8-16 16-32 [tundra]")
    if opt.photo:
        ref = image(opt.photo)
        if ref.shape[:2] != (2983, 6497):
            raise ValueError("Expected the 6497 by 2983 original panorama")
        analyse("photo", ref[739 : 739 + HEIGHT, 880 : 880 + WIDTH], None, masks)
    analyse(opt.prefix.name, image(base + "-display.png"), raw[:, :, 23], masks)


if __name__ == "__main__":
    cv2.setNumThreads(1)
    main()
