"""Directional errors and an independent physical strip on the moving AA-5 pane."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

if __package__:
    from . import compare, glaze
else:
    import compare
    import glaze


# Contiguous whole seconds outside the six appearance-fit windows.
HOLD = (8, 9, 10, 14, 15, 17, 18, 20, 21, 22, 28, 29, 30)
LUMA = np.array([.0722, .7152, .2126], np.float32)
WIND = Path("shaders/traveler_wind.inc").read_text()
PLANE = glaze.numbers(WIND.split("plane{")[1].split("};")[0])
BENDS = glaze.numbers(WIND.split("profile[]{")[1].split("};")[0]).reshape(-1, 4)


def quadrature(poses, labels, size=48, scale=27.):
    """Estimate the diffuse return. Pass scale=None for the original lobe."""
    azimuth, z = np.meshgrid((np.arange(2 * size) + .5) * np.pi / size,
                             -1 + (np.arange(size) + .5) * 2 / size)
    r = np.sqrt(1 - z * z)
    d = np.stack((r * np.cos(azimuth), r * np.sin(azimuth), z), axis=2).reshape(-1, 3)
    v, u = np.mgrid[24:1080:48, 24:1920:48]
    camera = np.stack((u - 960, 1575 * np.ones_like(u), 540 - v), axis=2) / 1575.
    returned = []
    for t in compare.FIT:
        i = (t - 118) * 30
        keep = np.isin(labels[i, 6::12, 6::12], [0, 1, 2, 3, 4, 9])
        row = poses[i].astype(float)
        rotation = Rotation.from_rotvec(row[[6, 8, 7]] * [1, 1, -1])
        world = Rotation.from_euler("ZXY", row[3:6] * [-1, 1, 1])
        sun = np.array([-.34, .90, .39])
        lamp = (world * rotation).inv().apply(sun / np.linalg.norm(sun))
        eye = -rotation.inv().apply(row[[9, 11, 10]] * [1, 1, -1])
        ray = rotation.inv().apply(camera[keep])
        f = ray / ray[:, 1:2]
        for _ in range(10):
            radius = np.hypot(f @ BENDS[:, :3].T, .12)
            depth = 1. / (f @ PLANE + radius @ BENDS[:, 3])
            p = eye + ray * ((depth[:, None] - eye[1]) / ray[:, 1:2])
            f = p / p[:, 1:2]
        # Gradient of reciprocal depth on the homogeneous bearing.
        w = f @ BENDS[:, :3].T
        n = PLANE + (w / np.hypot(w, .12) * BENDS[:, 3]) @ BENDS[:, :3]
        n[:, 1] = 1. / depth - n[:, 0] * f[:, 0] - n[:, 2] * f[:, 2]
        n /= np.linalg.norm(n, axis=1, keepdims=True)

        mu = np.clip(d @ lamp, -1., 1.)
        chord = np.maximum(0., 1. - mu - .32 * (d[:, 2] - lamp[2]) ** 2)
        cone = 1.88 / (1. + 11.28 * chord) ** 2
        for normal in np.array_split(n, 12):
            tangent = [0., 0., 1.] - normal * normal[:, 2:]
            tangent /= np.sqrt(np.maximum(.05, 1. - normal[:, 2:] ** 2))
            vertical = (lamp - d) @ tangent.T
            weight = np.maximum(0., d @ normal.T)
            if scale is None:
                penalty = (2. * vertical) ** 6
            else:
                # RMS of a two-term secant of asin(sin(theta) / n).
                # Average the squared meridional projection of the chord.
                c2 = weight ** 2
                k = 1.493 ** 2 - 1.
                slope2 = c2 / (k + c2)
                bend2 = k * k * (1. - c2) / (k + c2) ** 3
                width = slope2 + .25 * (1. - mu[:, None]) * bend2
                penalty = (scale * vertical ** 2 * width) ** 3
            window = 1. / (1. + (1. - mu[:, None]) * penalty)
            # Equal solid angle, divide by the cosine integral pi.
            returned.append(4. * (weight * cone[:, None] * (1. - window)).mean(0))
    return np.percentile(np.concatenate(returned), (5, 50, 95))


def sheet_points(target):
    """Invert the curved acrylic chart. Input and output are in metres."""
    params = glaze.numbers(WIND.split("#else")[1])

    def image(xz):
        d = np.column_stack((xz[:, 0], np.ones(len(xz)), xz[:, 1]))
        p = d / (d @ PLANE + np.hypot(d @ BENDS[:, :3].T, .12) @ BENDS[:, 3])[:, None]
        q = p - params[:3]

        def coordinate(j):
            a = params[j:j + 3]
            b = params[j + 3:j + 12].reshape(3, 3)
            c = params[j + 12:j + 15]
            return q @ a + .5 * np.sum(q * (q @ b), axis=1) + (q @ c) ** 3 / 3

        return np.column_stack((coordinate(3), coordinate(18))), p

    shape = target.shape[:-1]
    target = target.reshape(-1, 2)
    xz = np.tile([.39, -.06], (len(target), 1))
    for _ in range(5):
        uv = image(xz)[0]
        a, b = [image(xz + d)[0] - uv for d in 1.e-5 * np.eye(2)]
        det = a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]
        du, dv = (uv - target).T
        xz -= 1.e-5 * np.column_stack((du * b[:, 1] - dv * b[:, 0],
                                      dv * a[:, 0] - du * a[:, 1])) / det[:, None]
    uv, p = image(xz)
    np.testing.assert_allclose(uv, target, atol=1.e-8)
    return (p[:, [0, 2, 1]] * [1, -1, 1]).reshape(*shape, 3).astype("f")


def streak():
    """Sample the long bright streak at half-millimetre spacing."""
    run, gap = np.mgrid[160.:360.:.5, 173.:233.:.5]
    target = run[..., None] * [.5371, -.84352] + gap[..., None] * [.84352, .5371]
    return sheet_points(.001 * target)


def stripe_profile(frame, chart, matrix, support):
    """Measure an elongated ridge against equal-width neighbouring strips."""
    p = cv.transform(chart, matrix)
    xy = np.float32([959.5, 539.5]) + 1575 * p[..., :2] / p[..., 2:]
    # Each station spans 20 mm. Keep a complete projected footprint.
    visible = cv.remap(support, xy, None, cv.INTER_LINEAR).reshape(10, -1).min(1) == 255
    gray = cv.remap(frame, xy, None, cv.INTER_LINEAR) @ LUMA
    high = gray - cv.GaussianBlur(gray, (23, 1), 3.7)
    line = np.clip(high, -24., 24.).reshape(10, 40, 120).mean(1)
    left, centre, right = line.reshape(10, 3, 40).max(2).T
    return np.where(visible, centre - .5 * (left + right), np.nan)


def pair(reference, path, poses, chart):
    # Compute native errors before spatial averaging. Count temporal
    # differences only on support common to both frames.
    matrices = Rotation.from_rotvec(poses[:, 6:9]).as_matrix()
    images = np.empty((2, len(poses), 45, 80, 3), "f")
    lines = np.empty((2, len(poses), 10), "f")
    native = np.zeros((len(poses), 4))
    masks = [compare.support(135), compare.support(0)]
    previous = None
    streams = compare.film(reference, 118), compare.film(path, 0)
    for i, frames in enumerate(zip(*streams, strict=True)):
        view = np.column_stack((matrices[i], poses[i, 9:12])).astype("f")
        mask = masks[i < 135]
        for j, frame in enumerate(frames):
            lines[j, i] = stripe_profile(frame, chart, view, mask)
            images[j, i] = cv.resize(frame.astype("f"), (80, 45), interpolation=cv.INTER_AREA)
        a, b = frames
        count = cv.countNonZero(mask)
        native[i, :2] = count, count * np.mean(cv.mean(cv.absdiff(a, b), mask)[:3])
        signed = cv.transform(cv.subtract(a, b, dtype=cv.CV_32F), LUMA[None])
        if i:
            both = cv.bitwise_and(previous[1], mask)
            count = cv.countNonZero(both)
            native[i, 2:] = count, count * cv.mean(cv.absdiff(signed, previous[0]), both)[0]
        previous = signed, mask
    return native, images, lines


def report(classes, poses, native, images, lines):
    i = np.arange(len(poses))
    masks = np.array([compare.support(135), compare.support(0)])
    valid = masks[(i < 135).astype(int), ::4, ::4] != 0
    tiles = np.where(valid, classes, 255).reshape(len(i), 45, 6, 80, 6)
    pure = tiles.min((2, 4)) == tiles.max((2, 4))
    kind = tiles[:, :, 0, :, 0]
    land = kind == 2

    # Height difference in cabin directions. A turning head changes the
    # camera direction and the relative angle between eye, pane and lamp.
    rotation = Rotation.from_rotvec(poses[:, [6, 8, 7]] * [1, 1, -1])
    world = Rotation.from_euler("ZXY", poses[:, 3:6] * [-1, 1, 1])
    sun = np.array([-.34, .90, .39])
    direction = (world * rotation).inv().apply(sun / np.linalg.norm(sun))
    v, u = np.mgrid[12:1080:24, 12:1920:24]
    ray = np.stack((u - 960, 1575 * np.ones_like(u), 540 - v), axis=2)
    ray = ray / np.linalg.norm(ray, axis=2, keepdims=True)
    dz = direction[:, 2, None, None] - np.einsum("xyk,nk->nxy", ray, rotation.as_matrix()[:, :, 2])

    # Rank by the near-sun solid angle of the clear aperture, with no
    # dependence on the measured image colours. Use one ray per tile.
    mu = np.einsum("xyk,nk->nxy", ray, world.inv().apply(sun / np.linalg.norm(sun)))
    clear = np.isin(classes[:, 3::6, 3::6], [0, 1, 2, 3, 19])
    peaks = np.nanquantile(np.where(clear, mu, np.nan), .95, axis=(1, 2))
    held = np.isin(i // 30, HOLD)
    extra = ~(held | np.isin(i // 30 + 118, compare.FIT))
    sunny = peaks >= np.quantile(peaks, .75)
    for name, split in (("Held", held), ("Extra", extra), ("Sunward", sunny), ("Full", i >= 0)):
        keep = split & np.r_[False, split[:-1]]
        count, err = native[split, :2].sum(0)
        pairs, delta = native[keep, 2:].sum(0)
        print(f"{name:8} {split.sum():3d} frames  RGB MAE {err/count:.4f}"
              f"   delta Y MAE {delta/pairs:.4f}")

    a, b = images
    pilot, game = lines
    error = b - a
    y = error @ LUMA
    for name, split in (("Held", held), ("Full", i >= 0)):
        print(name, int(split.sum()), "frames")
        for key, group in (("Sky", kind == 0), ("Blade", kind == 4), ("Runway", kind == 3),
                           ("Cowl", kind == 9), ("Land", land), ("Left", land & (u < 960)),
                           ("Right", land & (u > 960)), ("Tail", land & (dz >= .60))):
            mask = pure & group & split[:, None, None]
            if mask.any():
                print(f"{key:8} {mask.sum():6d} tiles   RGB MAE {abs(error[mask]).mean():6.3f}"
                      f"   Y bias {y[mask].mean():+6.3f}")
        keep = split[:, None] & np.isfinite(pilot) & np.isfinite(game)
        previous = keep[1:] & keep[:-1]
        delta = np.diff(game - pilot, axis=0)
        print(f"Ridge   {keep.sum():7d} stations   pilot {pilot[keep].mean():.3f}"
              f"   game {game[keep].mean():.3f}   MAE {abs(game[keep] - pilot[keep]).mean():.3f}"
              f"   delta MAE {abs(delta[previous]).mean():.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("classes", type=Path, help="output of survey-gaps")
    parser.add_argument("game", type=Path, nargs="+")
    args = parser.parse_args()
    cv.setNumThreads(1)
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(compare.FRAMES, 16)
    labels = np.memmap(args.classes, "u1", "r").reshape(compare.FRAMES, 270, 480)
    print("Diffuse equivalent, p5 p50 p95", quadrature(poses, labels).round(5))
    chart = streak()
    for path in args.game:
        print(path)
        report(labels, poses, *pair(args.reference, path, poses, chart))


if __name__ == "__main__":
    main()
