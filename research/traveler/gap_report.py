"""Summarise native F4 error, material energy, common motion and lens tests."""

import argparse
from pathlib import Path

import numpy as np
import skytrack
from gaps import LABELS, PARTS, N

FAMILIES = {
    "ground": [2, 3],
    "sky + port": [0, 1, 19],
    "propeller": [4, 5],
    "surround": [6, 7, 8, 16, 18],
    "latch": [14],
    "compass": [11],
    "nose + deck": [9, 10, 13, 15, 17],
    "receiver": [12],
}


def halves(n):
    train = (np.arange(n) // 30) % 2 == 0
    return train, ~train


def contributions(a):
    s = {k: v.sum(0) for k, v in a.items()}
    w = s["area"].sum()
    m = s["mse"].sum() / w
    t = s["temporal"].sum()
    y = s["ymse"].sum()
    print(
        f"{int(16 * w)} pixels    RGB MAE {s['mae'].sum() / w:.4f}    MSE {m:.3f}    "
        f"PSNR {10 * np.log10(255**2 / max(1e-12, m)):.3f}    temporal Y MAE {t / s['pairs'].sum():.4f}"
    )
    n = np.maximum(1.0, s["area"])
    frame = np.maximum(1.0, a["area"])
    bias = sum(s[c] ** 2 / n for c in "bgr") / 3.0
    free = sum((a[c] ** 2 / frame).sum(0) for c in "bgr") / 3.0
    stable = np.zeros(N)
    # Predict a single material offset from every other second.
    for train in halves(len(frame)):
        for c in "bgr":
            q = a[c][train].sum(0) / np.maximum(1.0, a["area"][train].sum(0))
            stable += q * (2 * a[c][~train].sum(0) - q * a["area"][~train].sum(0)) / 3.0
    levels = np.stack(
        (
            bias,
            free - bias,
            s["mse24"] - free,
            s["mse4"] - s["mse24"],
            s["mse"] - s["mse4"],
        )
    )
    if levels.min() < -0.01:
        raise ValueError("Non-nested supports")
    if m == 0.0:
        return
    print("Share of RGB squared error, percent")
    print(
        "  region mean / varying mean / 24px / 4px / subcell",
        (100.0 * levels.sum(1) / (m * w)).round(2),
    )
    print(
        "  non-neutral colour", round(100 * (1.0 - s["achromatic"].sum() / (m * w)), 2)
    )
    print("  stable offsets, held out", round(100 * stable.sum() / (m * w), 2))
    print(
        "Share of squared Y error compatible with small shifts",
        round(100 * s["shift"].sum() / max(y, 1e-12), 2),
    )
    if t:
        print(
            "Share of temporal absolute error at transitions",
            round(100 * s["change"].sum() / t, 2),
        )
        print(
            "Share with blade at either endpoint",
            round(100 * s["sweep-pair"].sum() / t, 2),
        )
    print(
        "Region          area%  abs%    sq%   dt%   MAE    dY     RGB bias        fixed%  dir% sub4 ref/game"
    )

    def show(name, ids):
        total = {k: v[ids].sum() for k, v in s.items()}
        count = total["area"]
        if not count:
            return
        shares = [
            100 * total[k] / max(s[k].sum(), 1e-12)
            for k in ("area", "mae", "mse", "temporal")
        ]
        local = [total[k] / count for k in ("mae", "bias", "r", "g", "b")]
        test = [100 * stable[ids].sum() / (m * w), 100 * total["shift"] / max(y, 1e-12)]
        fine = [np.sqrt(total[k] / count) for k in ("ref4", "game4")]
        print(f"{name:14}", " ".join(f"{z:5.2f}" for z in shares + local + test + fine))

    for name, ids in FAMILIES.items():
        show(name, ids + [i + len(PARTS) for i in ids])
    print()
    for j in np.argsort(-s["mse"]):
        show(LABELS[j], [j])


def exposure(a):
    # A common gain change should move both sides together. Remove
    # each label mean first, since the visible proportions vary.
    areas = a["area"]
    residual = a["bias"]
    mean = residual.sum(0) / np.maximum(areas.sum(0), 1.0)
    partial = residual - mean[None] * areas
    outside, frame = (
        partial[:, g].sum(1) / areas[:, g].sum(1) for g in ([0, 1, 2, 3, 19], [6, 7, 8])
    )
    for name, p, q in (
        ("bias", outside, frame),
        ("change", np.diff(outside), np.diff(frame)),
    ):
        print(
            name,
            "outside/surround SD",
            np.round([p.std(), q.std()], 3),
            "r",
            round(np.corrcoef(p, q)[0, 1], 3),
        )


def appearance(cells, track, total):
    # Only tiles with one label and 36 valid 4x4 cells. Centre every
    # variable per material and exposure to remove the moving mean.
    k, v, u = np.where(cells[..., 1] == 36)
    info = cells[k, v, u]
    label = info[:, 0].astype(int)
    uv = np.column_stack(((u + 0.5) * 24.0 - 0.5, (v + 0.5) * 24.0 - 0.5))
    p = skytrack.rays(uv)
    slope = (p[:, 0] ** 2 + p[:, 2] ** 2) * (1575.0 / 960.0) ** 2
    ray = p / np.sqrt((p**2).sum(1))[:, None]
    r = skytrack.view(skytrack.read(track))
    x = np.einsum("ij,ij->i", r[k, 0], ray)
    z = np.einsum("ij,ij->i", r[k, 2], ray)
    key = N * k + label
    n = np.bincount(key)

    def centre(v):
        return v - (np.bincount(key, weights=v) / np.maximum(1, n))[key]

    source = centre(info[:, 2].astype(float))
    game = centre(info[:, 3].astype(float))
    # Fit only small diagnostic models. Compare predicting the held-out
    # error from scene contrast, then view direction, then radius squared.
    group = label + N * ((k // 30) % 2)
    design = [game / 100.0, centre(x), centre(z), centre(slope), game - source]
    gram = np.stack(
        [
            np.bincount(group, weights=i * j, minlength=2 * N).reshape(2, N)
            for i in design
            for j in design
        ],
        axis=-1,
    ).reshape(2, N, 5, 5)

    def explain(h, c, size):
        beta = np.linalg.solve(h[:size, :size] + np.eye(size) * 1.0e-6, h[:size, -1])
        return beta, 2.0 * (beta @ c[:size, -1]) - beta @ c[:size, :size] @ beta

    tests = {
        "all": list(range(N)),
        "outside": [0, 1, 2, 3],
        "cabin": [6, 7, 8, 9, 10, 11, 14, 18],
    }
    tests.update({PARTS[i]: [i] for i in range(len(PARTS))})
    print(
        "24px mean and 4–24px contrast SD, ref/game, r, then incremental held-out Y MSE %"
    )
    print(
        "Region           count     coarse       mid         r     level   angle    radial"
    )
    for name, ids in tests.items():
        idx = np.isin(label, ids)
        if idx.sum() < 1000:
            continue
        one, two = gram[:, ids].sum(axis=1)
        scores = np.zeros(3)
        for h, c in [(one, two), (two, one)]:
            scores += [explain(h, c, size)[1] for size in (1, 3, 4)]
        # 36 cells per complete tile. Centre and contrast tests overlap
        # the small-shift test, so keep the two estimates separate.
        gain = np.diff(np.r_[0.0, scores]) * 3600.0 / total
        rms = [np.sqrt(np.mean(a[idx] ** 2)) for a in (source, game)]
        mid = np.sqrt(np.mean(info[idx, 7:9].astype(float), axis=0))
        rho = np.corrcoef(source[idx], game[idx])[0, 1]
        print(
            f"{name:14}{idx.sum():8d}",
            " ".join(f"{v:6.2f}" for v in [*rms, *mid, rho]),
            " ".join(f"{v:7.3f}" for v in gain),
        )
        if name == "land":
            print(
                "  Land residual per 100 Y, ray x, ray z",
                explain(one + two, one + two, 3)[0].round(2),
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("record", type=Path)
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    args = parser.parse_args()
    with np.load(args.record) as data:
        if data["labels"].tolist() != LABELS:
            raise ValueError("Surface labels differ")
        stats = {k: data[k] for k in data.files if k not in ("tiles", "labels")}
        contributions(stats)
        if stats["ymse"].sum() > 0.0:
            exposure(stats)
            appearance(data["tiles"], args.track, stats["ymse"].sum())
