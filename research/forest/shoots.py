"""Cross-section and spectral reductions for the two conifer species.

The input is the unzipped h39f9t7fjg v2 archive. The CIE tables are the
same pair as research/botanics/spectra.py. Fits are offline only.
"""

import argparse
from pathlib import Path

import numpy as np


def illuminant(folder):
    xyz = np.loadtxt(folder / "CIE_xyz_1931_2deg.csv", delimiter=",")
    light = np.loadtxt(folder / "CIE_std_illum_D65.csv", delimiter=",")
    rgb = np.array(
        [
            [12831 / 3959, -329 / 214, -1974 / 3959],
            [-851781 / 878810, 1648619 / 878810, 36519 / 878810],
            [705 / 12673, -2585 / 12673, 705 / 667],
        ]
    )
    return xyz[:, 0], (rgb @ xyz[:, 1:].T) * np.interp(xyz[:, 0], *light.T)


def material(file, cmf, ids):
    names = file.open(encoding="utf-8-sig").readline().strip().split(";")[1:]
    table = np.loadtxt(file, delimiter=";", skiprows=1)
    wl, mat = cmf
    # Integrate only the measured band. Normalize with a unit reflector
    # over that same interval, never by padding missing spectral tails.
    visible = (wl >= table[0, 0]) & (wl <= table[-1, 0])
    weights = mat[:, visible]
    weights = weights / weights.sum(axis=1, keepdims=True)
    data = np.array(
        [np.interp(wl[visible], table[:, 0], table[:, 1 + names.index(k)]) for k in ids]
    )
    return data @ weights.T


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("measurements", type=Path)
    parser.add_argument("--cie", type=Path, default=Path(".cache/botanics"))
    args = parser.parse_args()
    cmf = illuminant(args.cie)
    stats = np.loadtxt(args.measurements, dtype=str)
    for name in ("Norway_Spruce", "Scots_Pine"):
        source = args.archive / name
        ids = [v.name for v in sorted((source / "3D_models").glob("*")) if v.is_dir()]
        fields = np.array([stats[stats[:, 0] == key, 1:].astype(float) for key in ids])
        if fields.shape != (len(ids), 12, 7) or not np.all(
            np.sort(fields[:, :, 0]) == np.arange(12)
        ):
            raise ValueError(f"{name} requires exactly 12 sight lines per sample")
        print(name, len(ids), "samples")
        span, width, runs = fields.mean(axis=(0, 1))[2:5]
        print(
            f"span {span:.3f} mm, occupied {width:.3f} mm, {runs:.2f} runs, {100 * (1 - width / span):.2f}% open"
        )
        for file in sorted((source / "spectra").glob("*.csv")):
            colour = material(file, cmf, ids)
            print(file.stem, "mean and std", colour.mean(0), colour.std(0))
            for age in "012":
                subset = colour[[key[-2] == age for key in ids]]
                print("  age", age, subset.mean(0))


if __name__ == "__main__":
    np.set_printoptions(precision=4)
    main()
