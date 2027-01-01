"""Measure acrylic detail under motion at the same physical points on both aircraft."""

import argparse
import re
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

if __package__:
    from . import compare, screen
else:
    import compare
    import screen


def numbers(s):
    return np.array([float(i) for i in re.findall(r"[-+]?\d+\.\d+", s)])


# Side plane in the reference cabin, including the offset of the return.
normal, right, up, corner = numbers(Path("shaders/traveler_pane.inc").read_text()).reshape(-1, 3)
bend = corner + .004 * right + .009 * up


def lip_normal(side, path):
    text = path.read_text()
    if "lipNormal{" in text:
        return numbers(text.split("lipNormal{")[1].split("};")[0])
    # Original survey before fitting the lower post independently.
    plane = np.cross(side[11] - side[6], side[6] - side[2])
    return plane / np.linalg.norm(plane)


def lip(path):
    side = screen.section("side", path)
    plane = lip_normal(side, path)
    arm = np.cross(side[2:] - side[:-2], plane)
    opening = side.copy()
    width = .0015 * np.clip((side[1:-1, 2:3] - .038) / .032, 0., 1.)
    opening[1:-1] += width * arm / np.linalg.norm(arm, axis=1, keepdims=True)
    return opening


def rail(path=Path("engine/traveler_sections.inc")):
    return screen.spline(lip(path), np.arange(4., 11.80, .01))


def retainer_error(coefficients, poses):
    """Reproject the curved lip onto the acrylic from each measured eye."""
    basis = np.column_stack((right, up, normal))
    local = 1000. * (rail() - bend) @ basis
    # Include the fading ends, through the beginning of the first tab.
    local = local[(local[:, 1] > -25.) & (local[:, 1] < 5.)]
    matrix = Rotation.from_rotvec(poses[:, 6:9]).as_matrix()
    centre = -np.einsum("ni,nij->nj", poses[:, 9:12], matrix)
    eye = 1000. * (centre[:, [0, 2, 1]] * [1, 1, -1] - bend) @ basis
    rays = local - eye[:, None, :]
    slope = rays[..., :2] / rays[..., 2:]
    point = local[:, :2] - slope * local[:, 2:]

    def evaluate(y):
        s = np.clip(.20 * y + 5., 0., 6.)
        i = np.minimum(s.astype(int), 5)
        t = (s - i)[..., None]
        a, b = coefficients[i], coefficients[i + 1]
        c = 3. * (b[..., :2] - a[..., :2]) - 2. * a[..., 2:] - b[..., 2:]
        d = a[..., 2:] + b[..., 2:] - 2. * (b[..., :2] - a[..., :2])
        return (a[..., :2] + t * (a[..., 2:] + t * (c + t * d)),
                .2 * (a[..., 2:] + t * (2. * c + 3. * d * t)))

    edge, derivative = evaluate(point[..., 1])
    v = slope[..., 1]
    y = point[..., 1] + edge[..., 1] * v / np.maximum(.5, 1. - derivative[..., 1] * v)
    edge, derivative = evaluate(y)
    tangent = np.stack((derivative[..., 0], np.ones_like(y)), axis=-1)
    tangent -= slope * derivative[..., 1:]
    delta = np.stack((edge[..., 0], y), axis=-1) - edge[..., 1:] * slope - point
    cross = delta[..., 0] * tangent[..., 1] - delta[..., 1] * tangent[..., 0]
    return abs(cross / np.linalg.norm(tangent, axis=-1))


def fit(poses):
    """Hermite coefficients for the upper retainer in millimetres."""
    x, y, depth = (1000. * (rail() - bend) @ np.column_stack((right, up, normal))).T
    valid = (y >= -25.) & (y < 5.)
    s = (y[valid] + 25.) * .2
    i = s.astype(int)
    t = s - i
    matrix = np.zeros((len(i), 14))
    rows = np.arange(len(i))
    h = t * t * (3. - 2. * t)
    matrix[rows, 2 * i] = 1. - h
    matrix[rows, 2 * i + 1] = t * (1. - t) ** 2
    matrix[rows, 2 * i + 2] = h
    matrix[rows, 2 * i + 3] = t * t * (t - 1.)
    target = np.column_stack((x, depth))[valid]
    coefficients = np.linalg.lstsq(matrix, target, rcond=None)[0]
    for v in coefficients.reshape(-1, 4):
        print("vec4(" + ",".join(f"{z:.3f}" for z in v) + "),")
    error = abs(matrix @ coefficients.round(3) - target).max(axis=0)
    print("Maximum lateral and normal errors (mm)", error.round(3))
    assert np.all(error < [.10, .40])
    shader = Path("shaders/traveler_screen.glsl").read_text()
    text = shader.split("=vec4[7](")[1].split(");")[0].replace("vec4", "")
    actual = np.fromstring(text.replace("(", "").replace(")", ""), sep=",").reshape(7, 4)
    np.testing.assert_array_equal(actual, coefficients.reshape(7, 4).round(3))
    distance = retainer_error(actual, poses)
    print("Projected edge errors (mm), p95 and maximum", np.percentile(distance, [95, 100]).round(3))
    assert distance.max() < .15


def patches():
    # Rectify to the survey coordinate system. Stay clear of the seal,
    # the post and the wire pair when measuring the clear aperture.
    y, x = np.mgrid[.017:-.062:-.0005, -.083:-.008:.0005]
    points = bend + x[..., None] * right + y[..., None] * up
    side = rail() - bend
    edge = np.interp(y, side @ up, side @ right)
    clear = (x < edge - .024) & (y > -.045)
    yield "side", points, clear
    yield "wipe", points, clear & (x > -.049) & (y < -.007)

    # The projecting lip has its own depth. Sample both sides of that
    # edge, including the secondary return just inside the aperture.
    centre = rail()[245:720:2]
    tangent = np.gradient(centre, axis=0)
    inward = np.cross(normal, tangent)
    inward /= np.linalg.norm(inward, axis=1, keepdims=True)
    offset = np.arange(-.005, .006, .00025)
    strip = centre[None] + offset[:, None, None] * inward[None]
    yield "lip", strip, np.ones(strip.shape[:2], dtype=bool)

    # Evaluate the curved windshield in its nominal ray coordinates.
    data = Path("shaders/traveler_wind.inc").read_text()
    plane = numbers(data.split("plane{")[1].split("};")[0])
    bends = numbers(data.split("profile[]{")[1].split("};")[0]).reshape(-1, 4)
    z, x = np.mgrid[.20:0.:-.001, -.34:-.085:.001]
    v = np.stack((x, np.ones_like(x), z), axis=-1)
    depth = 1. / (v @ plane + np.hypot(v @ bends[:, :3].T, .12) @ bends[:, 3])
    surface = v * depth[..., None]
    seal = screen.section("seal")
    gap = np.interp(x, seal[:, 0] / seal[:, 1], seal[:, 2] / seal[:, 1]) - z
    yield "front", surface, (gap > .042) & (z > .015)
    yield "bond", surface, (gap > .003) & (gap < .038) & (x < -.18)


def measure(indices, reference, game):
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(-1, 16)
    charts = [(key, np.float32(p[..., [0, 2, 1]] * [1, -1, 1]), m) for key, p, m in patches()]
    previous = {}
    totals = {}
    for i, a, b in zip(indices, reference, game, strict=True):
        row = poses[i]
        m = Rotation.from_rotvec(row[6:9]).as_matrix()
        view = np.float32(np.column_stack((m, row[9:12])))
        valid = compare.support(i)
        for key, points, chart in charts:
            q = cv.transform(points, view)
            uv = np.float32([959.5, 539.5]) + 1575 * q[..., :2] / q[..., 2:]
            # Exclude support adjacent to an overlay or image boundary.
            mask = cv.remap(valid, uv, None, cv.INTER_LINEAR)
            mask = cv.erode(mask, np.ones((9, 9), np.uint8)) == 255
            if key == "front" or key == "bond":
                # Drop the distant terrain and ridge, using bearings only.
                pitch, bank = row[4:6]
                dy = np.sin(bank) * q[..., 0] + np.cos(bank) * q[..., 1]
                mask &= np.tan(pitch) * q[..., 2] - dy > .015 * q[..., 2]
            mask &= chart
            rgb = [cv.remap(im, uv, None, cv.INTER_LINEAR) for im in (a, b)]
            grey = [cv.cvtColor(im, cv.COLOR_BGR2GRAY).astype(np.float32) for im in rgb]
            high = [np.abs(im - cv.GaussianBlur(im, (0, 0), 4.))[mask].sum() for im in grey]
            error = cv.absdiff(*rgb)[mask].sum() / 3.
            v = np.array([mask.sum(), error, *high, 0., 0., 0., 0.])
            if key in previous:
                j, old, support = previous[key]
                if j == i - 1:
                    both = support & mask
                    da, db = [(now - then)[both] for now, then in zip(grey, old)]
                    v[4:] = both.sum(), abs(da).sum(), abs(db).sum(), abs(da - db).sum()
            previous[key] = i, grey, mask
            totals[key] = totals.get(key, 0.) + v
    print("Patch     samples     RGB   detail A/B     motion A/B    delta MAE")
    for key, values in totals.items():
        n, error, lo, hi, count, da, db, difference = values
        if n == 0:
            continue
        print(f"{key:6} {int(n):10d}  {error/n:6.2f} {lo/n:6.2f} {hi/n:6.2f}" +
              (f"  {da/count:6.2f} {db/count:6.2f}    {difference/count:6.2f}" if count else ""))


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path)
    args = parser.parse_args()
    fit(np.fromfile("assets/kerrville.track", dtype="<f4").reshape(-1, 16))
    if args.game.is_dir():
        for label, times in (("Fit", compare.FIT), ("Check", compare.CHECK)):
            print(label)
            measure([(x - 118) * 30 for x in times], compare.stills(args.reference, times),
                    compare.stills(args.game, times))
    else:
        measure(range(compare.FRAMES), compare.film(args.reference, 118), compare.film(args.game, 0))
