"""Check analytic air paths, outer terrain and paired Kerrville region measurements."""

import argparse
import subprocess
from pathlib import Path

import numpy as np

from research.traveler import compare


def slant():
    # Integrate exponential density on straight rays over a spherical Earth
    # to 40 scale heights above the eye. Use a rationalized altitude difference.
    radius = 6_371_000.0
    x, w = np.polynomial.legendre.leggauss(128)
    for half, curvature in ((3400., .0004901), (22.18, .000003198)):
        scale = half / np.log(2.)
        top = 40. * scale
        for eye in (0., 10., 50., 160., 430., 820., 1620., 3200., 4800.):
            r = radius + eye
            dip = np.arccos(radius / r)
            z = np.sin(np.linspace(-dip, .5*np.pi, 3601))
            end = np.sqrt((r*z)**2 + top*(2.*r+top)) - r*z
            d = .5 * end[:, None] * (1. + x)
            a = d * (d + 2.*r*z[:, None])
            altitude = eye + a / (r + np.sqrt(r**2 + a))
            exact = (np.exp(-altitude/scale) @ w) * (.5 * end/scale)

            up = np.exp(-eye/scale) / (.655*np.abs(z) + np.sqrt(.345**2 * z**2 + curvature))
            tangent = np.maximum(0., eye - r*z**2*(.5 + .125*z**2))
            reflected = 2./np.sqrt(curvature) * np.exp(-tangent/scale) - up
            fitted = np.where(z >= 0., up, reflected)
            error = np.max(np.abs(fitted / exact - 1.))
            print(f"{scale:.0f} m layer  eye {eye:4.0f} m  worst {error:.3%}")


def mixed_layer():
    # Test the divided difference including coincident and distant endpoints.
    height = 220.
    knots = np.r_[0., np.geomspace(.05, 4800., 80)] / height
    x, y = np.meshgrid(knots, knots)
    x, y = x.ravel(), y.ravel()
    t, w = np.polynomial.legendre.leggauss(96)
    z = x[:, None] + (y - x)[:, None] * .5 * (1. + t)
    exact = .5 * (((1. + z**2) ** -1.5) @ w)
    a, b = 1. / np.sqrt(1. + x**2), 1. / np.sqrt(1. + y**2)
    fitted = (a*b)**2 * (x + y + 1.e-8) / (x*a + y*b + 1.e-8)
    error = np.max(np.abs(fitted / exact - 1.))
    vertical = .0000153 * 3400. + .0006747 * np.log(2.) * height
    print(f"Mixed layer  vertical optical depth {vertical:.5f}  worst {error:.2e}")


def valley(path):
    raw = subprocess.check_output(["zstd", "-qdc", str(path)])
    if not raw.startswith(b"EFVALE01"):
        raise ValueError(f"{path} has an unexpected layout")
    grid = np.frombuffer(raw, "<u2", offset=8, count=384**2).reshape(384, 384) / 128. - 192.
    y, x = np.mgrid[:384, :384]
    plane = np.stack([np.ones_like(x), (x+.5)/192.-1., (y+.5)/192.-1.], axis=-1)

    def estimate(mask):
        return np.linalg.lstsq(plane[mask], grid[mask], rcond=None)[0]

    coeff = estimate(np.ones_like(x, dtype=bool))
    print("Regional plane", coeff.round(3))
    z = grid - (plane @ coeff)
    for k in (4, 8, 16, 32, 48, 64):
        diff = np.r_[(z[:, k:] - z[:, :-k]).ravel(), (z[k:] - z[:-k]).ravel()]
        correlation = 1. - np.mean(diff**2) / (2.*z.var())
        span = 160.*k
        half = -span / np.log2(correlation)

        # Refit the mean plane inside the smaller extent. Predict the
        # edge on normal transects from the retained data only.
        i, j = np.clip(x, k, 383-k), np.clip(y, k, 383-k)
        inside = (i == x) & (j == y)
        edge = (((x == 0) | (x == 383)) & (j == y)
                | ((y == 0) | (y == 383)) & (i == x))
        rim = grid[j[edge], i[edge]]
        trend = plane[j[edge], i[edge]] @ estimate(inside)
        predicted = trend + (rim - trend) * np.exp2(-span / 5000.)
        before = np.sqrt(np.mean((grid[edge] - rim)**2))
        after = np.sqrt(np.mean((grid[edge] - predicted)**2))
        print(f"{span:5.0f} m  half distance {half:5.0f} m  edge RMS {before:.2f} -> {after:.2f} m")


def regions(path):
    with np.load(path) as data:
        names = data["labels"].tolist()
        samples = {key: data[key] for key in ("mae", "area", "temporal", "pairs")}
    frames = np.arange(len(samples["area"]))
    if len(frames) != compare.FRAMES:
        raise ValueError(f"{path} must cover the full comparison")
    checks = np.isin(frames // 30, np.asarray(compare.CHECK) - 118)
    for group, rows in (("film", frames), ("check intervals", frames[checks])):
        print(path, group)
        sums = {key: values[rows].sum(axis=0) for key, values in samples.items()}
        sky = ["sky", "skyline", "side-pane"]
        combined = sky + [name + "-edge" for name in sky]
        for label in [*sky, "combined", "all"]:
            selected = combined if label == "combined" else [label]
            index = np.isin(names, selected if label != "all" else names)
            area = sums["area"][index].sum()
            pairs = sums["pairs"][index].sum()
            if not area or not pairs:
                raise ValueError(f"{path} has incomplete samples for {label}")
            rgb = sums["mae"][index].sum() / area
            motion = sums["temporal"][index].sum() / pairs
            print(f"  {label:12} RGB {rgb:.4f}  temporal Y {motion:.4f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("records", nargs="*", type=Path, help="Local results from gaps.py")
    parser.add_argument("--valley", type=Path, help="Local kerrville.valley.zst archive")
    args = parser.parse_args()
    slant()
    mixed_layer()
    if args.valley:
        valley(args.valley)
    for record in args.records:
        regions(record)
