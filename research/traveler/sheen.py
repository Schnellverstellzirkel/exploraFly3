"""Measure the worn windscreen shoulder on a physical chart, through a full landing."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

if __package__:
    from . import acrylic, compare, groove, veil
else:
    import acrylic
    import compare
    import groove
    import veil


def stations(step):
    v, u = np.mgrid[-128:129:step, -200:201:step]
    radius = ((u * .009) ** 2 + (v * .014) ** 2) / 3.3
    keep = radius < 1.
    r = radius[keep]
    return u[keep] - 238., v[keep] + 192., (1. - r) ** 2 * (1. + 2. * r)


def transport(poses, size):
    """Compare projected broad lobe integrals, including the actual aperture."""
    x, y, density = stations(48)
    _, _, normals, du, dv = groove.surface(x[:, None], y[:, None])
    n = normals[:, 0]
    az, z = np.meshgrid((np.arange(2 * size) + .5) * np.pi / size,
                        (np.arange(size) + .5) * 2. / size - 1.)
    r = np.sqrt(1. - z * z)
    d = np.column_stack(((r * np.cos(az)).ravel(), (r * np.sin(az)).ravel(), z.ravel()))
    cosine = np.maximum(0., d @ n.T)
    c2 = cosine ** 2
    k = 1.493 ** 2 - 1.
    inverse = 1. / (k + c2)
    tangent = (np.array([0., 0., 1.]) - n * n[:, 2:]) / np.sqrt(
        np.maximum(.05, 1. - n[:, 2:] ** 2))
    u = .973045 * du[:, 0] - .230616 * dv[:, 0]
    v = .230616 * du[:, 0] + .973045 * dv[:, 0]
    centre = np.array([.390, .316, .257])
    radius = .30 * centre

    def integral(sun):
        mu = np.clip(d @ sun, -1., 1.)
        delta = sun - d
        vertical = delta @ tangent.T
        chord = np.maximum(0., 1. - mu - .32 * delta[:, 2] ** 2)
        cone = 1.88 / (1. + 11.28 * chord) ** 2
        scale = inverse * (c2 + .25 * (1. - mu[:, None]) * (1. - c2) * (k * inverse) ** 2)
        halo = cone[:, None] / (1. + (1. - mu[:, None]) * (27. * vertical ** 2 * scale) ** 3)
        across = (delta @ v.T)[..., None]
        along = delta @ u.T
        lobes = np.exp2(-((across - centre) / radius) ** 2)
        lobes += np.exp2(-((across + centre) / radius) ** 2)
        phase = (.1103178 / .62) * np.exp2(-(along / .62) ** 2)[..., None] * lobes / radius
        # Equal solid angle, so the common factor cancels in the ratio.
        original = (halo * cosine).sum(0)
        moved = (phase * cosine[..., None]).sum(0) * [.92, .88, .86]
        t = np.clip((n @ sun - .45) / .35, 0., 1.)
        weight = density * t ** 2 * (3. - 2. * t)
        return (moved / original[:, None] - 1.) * weight[:, None] * [.30, .11, .157]

    rows = poses[::90]
    head = Rotation.from_rotvec(rows[:, [6, 8, 7]] * [1, 1, -1])
    world = Rotation.from_euler("ZXY", rows[:, 3:6] * [-1, 1, 1])
    flight = (world * head).inv().apply(groove.SUN)
    a, e = np.radians(np.meshgrid(np.arange(-130, 100, 30), [0, 20, 45, 68, 85]))
    other = np.stack((np.sin(a) * np.cos(e), np.cos(a) * np.cos(e), np.sin(e)), axis=2)
    for label, suns in (("flight", flight), ("sweep", other.reshape(-1, 3))):
        samples = np.vstack([integral(sun) for sun in suns])
        print(f"{label} {len(suns)} lamps, {len(n)} stations. Projected flux change in percent"
              " (min, p5, median, p95, max by RGB).")
        print(np.percentile(100 * samples, [0, 5, 50, 95, 100], axis=0).round(3))


def profile(labels, poses, source, paths):
    u, v, _ = stations(4)
    points = veil.sheet_points(np.column_stack((u, v))[:, None, :] * .001)
    masks = [compare.support(135), compare.support(0)]
    streams = [compare.film(source, 118)] + [compare.film(p, 0) for p in paths]
    # Keep one sample per station instead of weighting by projected area.
    # Require the same class throughout the surrounding 12 x 12 pixels.
    n = len(points)
    previous = np.zeros((len(paths), n), "f")
    last = np.full(n, -1)
    records = np.zeros((len(paths), len(poses), 4, 7))
    for i, frames in enumerate(zip(*streams, strict=True)):
        row = poses[i]
        view = np.column_stack((Rotation.from_rotvec(row[6:9]).as_matrix(), row[9:12]))
        coord = acrylic.project(points, view.astype("f"))[:, 0]
        x, y = np.rint(coord).astype(int).T
        valid = (x >= 4) & (x < 1916) & (y >= 4) & (y < 1076)
        x, y = np.clip(x, 0, 1919), np.clip(y, 0, 1079)
        kind = labels[i, y // 4, x // 4]
        valid &= (masks[i < 135][y, x] != 0) & (kind < 4)
        valid &= cv.erode(labels[i], None)[y // 4, x // 4] == kind
        valid &= cv.dilate(labels[i], None)[y // 4, x // 4] == kind
        kind = np.where(valid, kind, -1)
        ref = frames[0][y, x].astype("f")
        for j, game in enumerate(frames[1:]):
            err = game[y, x] - ref
            dy = err @ veil.LUMA
            for k in range(4):
                sel = kind == k
                both = sel & (last == k)
                records[j, i, k] = [sel.sum(), abs(err[sel]).sum() / 3.,
                                    *err[sel].sum(0)[::-1], both.sum(),
                                    abs(dy[both] - previous[j, both]).sum()]
            previous[j] = dy
        last = kind
    return records


def report(records, paths):
    frames = np.arange(records.shape[1])
    for game, data in zip(paths, records, strict=True):
        print(game)

        def group(name, values, subset):
            s = values.copy()
            s[~np.r_[False, subset[:-1]], 5:] = 0.
            count, e, r, g, b, pairs, delta = s[subset].sum(0)
            if count and pairs:
                print(f"{name:10s} {count:7.0f} RGB MAE {e/count:6.3f}."
                      f" Bias {r/count:+6.2f} {g/count:+6.2f} {b/count:+6.2f}."
                      f" Delta Y MAE {delta/pairs:6.3f}.")

        for key, split in groove.subsets(frames).items():
            group(key, data.sum(1), split)
        for k, surface in enumerate(("sky", "skyline", "land", "runway")):
            group(surface, data[:, k], frames >= 0)
        group("early land", data[:, 2], frames < 180)
        group("held land", data[:, 2], (frames >= 240) & (frames < 330))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("classes", type=Path)
    parser.add_argument("games", type=Path, nargs="+")
    parser.add_argument("--energy", type=int, default=0, help="quadrature size, e.g. 48")
    args = parser.parse_args()
    cv.setNumThreads(1)
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(compare.FRAMES, 16)
    if args.energy:
        transport(poses, args.energy)
    labels = np.memmap(args.classes, "u1", "r").reshape(compare.FRAMES, 270, 480)
    report(profile(labels, poses, args.source, args.games), args.games)


if __name__ == "__main__":
    main()
