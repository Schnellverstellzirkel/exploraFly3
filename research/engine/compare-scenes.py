"""Measure paired game outputs. No image alignment, blur or resampling."""

import argparse
import os
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image

SHOTS = {
    "river": "--route 1 --mount cockpit --no-glasses --start 4 --single",
    "lens": "--route 1 --mount cockpit --glasses --start 4 --single",
    "water": "--route 7 --mount chase --start 2 --single",
    "island": "--route 3 --mount fin --start 4 --single",
    "geir": "--route 2 --mount chase --start 5 --single",
    "ice": "--route 12 --mount port --start 4 --single",
    "sand": "--route 4 --mount chase --start 7 --single",
    "bank": "--route 8 --mount port --start 2 --single",
    "tex": "--airfield --start 13",
    "tex24": "--airfield --start 24",
}


def capture(tree, out):
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, FLY_PILOT="default")
    for name, args in SHOTS.items():
        cmd = ["build/fly", "--size", "1920x1080", "--capture", str(out / (name + ".png"))]
        with (out / (name + ".log")).open("w") as log:
            subprocess.run(
                cmd + args.split(),
                cwd=tree,
                check=True,
                stdout=log,
                stderr=subprocess.STDOUT,
                env=env,
            )


def patch_error(error, width=128):
    # Include every patch, even at the last possible row or column.
    total = np.zeros(tuple(n + 1 for n in error.shape), dtype=np.float64)
    total[1:, 1:] = error.cumsum(axis=0, dtype=np.float64).cumsum(axis=1)
    rows = total[width:, :] - total[:-width, :]
    patches = (rows[:, width:] - rows[:, :-width]) / (width * width)
    y, x = np.unravel_index(patches.argmax(), patches.shape)
    return patches[y, x], x, y


def compare(before, after):
    print("Scene      RGB MAE   P99 max    worst 128² mean at top left (x, y)")
    for name in SHOTS:
        source, test = [
            np.array(Image.open(folder / (name + ".png")).convert("RGB"), dtype=np.int16)
            for folder in (before, after)
        ]
        if source.shape != test.shape or source.shape != (1080, 1920, 3):
            raise ValueError(f"{name} requires matching 1920×1080 captures")
        delta = np.abs(test - source)
        p99 = np.percentile(delta.max(axis=2), 99)
        worst, x, y = patch_error(delta.mean(axis=2))
        print(f"{name:10}  {delta.mean():6.2f} {p99:8.1f}            {worst:6.2f}   {x:4d}, {y:4d}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--capture", nargs=2, metavar=("BEFORE_TREE", "AFTER_TREE"), type=Path)
    args = parser.parse_args()
    if args.capture:
        for folder, tree in zip((args.before, args.after), args.capture):
            capture(tree, folder.resolve())
    compare(args.before, args.after)
