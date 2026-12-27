"""Plot-blocked colour estimates from Finnish boreal samples. See ground.md."""

import argparse
import csv
from pathlib import Path

import numpy as np
from shoots import illuminant


def rows(path, skip=0):
    with path.open(encoding="utf-8-sig") as source:
        for _ in range(skip):
            next(source)
        yield from csv.DictReader(source)


def factors(folder, cmf):
    wl, mat = cmf
    basis = mat / mat.sum(axis=1, keepdims=True)

    def integrate(row):
        values = np.array([float(row["wl" + str(int(x))]) for x in wl])
        assert np.all(np.isfinite(values))
        return basis @ values

    obs = list(rows(folder / "spectral_measurements.csv", 2))
    for k in ("dw", "fe", "ma", "ox"):
        data = np.stack([integrate(r) for r in obs if r["sample_ID"].startswith(k)])
        print(k, len(data), np.round(np.median(data, axis=0), 5))

    def key(r):
        return (r["Plot_ID"], r["Quadrat_ID"])

    measurements = {
        key(r): integrate(r) for r in rows(folder / "spectral_data_quadrat_level_smoothed.csv")
    }
    x, y, g = [], [], []
    for r in rows(folder / "other_data_quadrat_level.csv"):
        if key(r) not in measurements:
            continue
        cover = np.array([float(v) for f, v in r.items() if f.startswith("CF_")])
        # Pool rare covers with their closest well sampled category.
        x.append([sum(cover[:4]), cover[4], cover[5], cover[6] + cover[7], cover[8] + cover[9]])
        y.append(measurements[key(r)])
        g.append(r["Plot_ID"])
    return np.array(x), np.array(y), np.array(g)


def robust(x, y, ridge=1.0):
    # Pure litter, stone and moss are rare. Use the medians of the
    # strongest examples as weak priors in the linear unmixing problem.
    anchor = np.stack([np.median(y[np.argsort(col, kind="stable")[-10:]], axis=0) for col in x.T])
    w = np.ones(len(x))
    for i in range(12):
        coef = np.linalg.lstsq(
            np.vstack((x * w[:, None], np.sqrt(ridge) * np.eye(x.shape[1]))),
            np.vstack((y * w[:, None], np.sqrt(ridge) * anchor)),
            rcond=None,
        )[0]
        r = np.sqrt(np.mean((x @ coef - y) ** 2, axis=1))
        w = np.sqrt(np.clip(np.median(r) * 1.5 / np.maximum(r, 1e-8), 0.0, 1.0))
    return coef


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path)
    parser.add_argument("cie", type=Path)
    args = parser.parse_args()
    x, y, g = factors(args.samples, illuminant(args.cie))
    print(
        "quadrats",
        len(x),
        "plots",
        len(set(g)),
        "min,max",
        x.sum(axis=1).min(),
        x.sum(axis=1).max(),
    )
    print("support", np.round(x.sum(axis=0), 2))
    fit = robust(x, y)
    print(np.round(fit, 5))
    error = np.zeros((len(y), 2))
    for p in set(g):
        train = g != p
        test = ~train
        for j, pred in enumerate(
            [np.median(y[train], axis=0), x[test] @ robust(x[train], y[train])]
        ):
            error[test, j] = np.abs(pred - y[test]).mean(axis=1)
    print("held-out plot MAE", np.round(error.mean(axis=0), 6))


if __name__ == "__main__":
    main()
