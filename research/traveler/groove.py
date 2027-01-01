"""Measure angular scatter on a patch of curved glazing in the AA-5 approach."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

if __package__:
    from . import acrylic, compare, glaze, veil
else:
    import acrylic
    import compare
    import glaze
    import veil


SUN = np.array([-.34, .90, .39])
SUN /= np.linalg.norm(SUN)
PITCH = .5
AXIS = np.array([.8315, .5555])


def surface(x, y):
    """Positions and tangent gradients of stations in sheet millimetres."""
    points = veil.sheet_points(np.stack((x, y), axis=2) * .001)
    p = points[..., [0, 2, 1]] * [1, 1, -1]
    bends = veil.BENDS
    w = p @ bends[:, :3].T
    r = np.hypot(w, .12 * p[..., 1:2])
    n = veil.PLANE + (w / r * bends[:, 3]) @ bends[:, :3]
    n[..., 1] += .0144 * p[..., 1] * ((1. / r) @ bends[:, 3])
    n /= np.linalg.norm(n, axis=2, keepdims=True)

    params = glaze.numbers(veil.WIND.split("#else")[1])
    z = p - params[:3]

    def gradient(j):
        a = params[j:j + 3]
        b = params[j + 3:j + 12].reshape(3, 3)
        c = params[j + 12:j + 15]
        g = a + z @ b + (z @ c)[..., None] ** 2 * c
        return g - n * (g * n).sum(2, keepdims=True)

    return points, p, n, gradient(3), gradient(18)


def directions(row, p, gu, gv):
    head = Rotation.from_rotvec(row[[6, 8, 7]] * [1, 1, -1])
    world = Rotation.from_euler("ZXY", row[3:6] * [-1, 1, 1])
    lamp = (world * head).inv().apply(SUN)
    eye = -head.inv().apply(row[[9, 11, 10]] * [1, 1, -1])
    d = p - eye
    change = lamp - d / np.linalg.norm(d, axis=2, keepdims=True)
    return np.stack([(change * g).sum(2) for g in (gu, gv)], axis=2)


def crest(frame, uv, selected):
    """Locate a bright peak without assuming a groove orientation."""
    values = cv.remap(frame, uv, None, cv.INTER_LINEAR) @ veil.LUMA
    high = cv.GaussianBlur(values, (9, 9), 1.6) - cv.GaussianBlur(values, (47, 41), 7.5)
    _, peak, _, (u, v) = cv.minMaxLoc(high, mask=np.uint8(selected))
    return v, u, peak


def survey(source, games, labels, poses, chips):
    y, x = np.mgrid[160.:114.:-PITCH, -273.:-208.:PITCH]
    points, p, _, gu, gv = surface(x, y)
    # Restrict detection to the clear sky, away from the adjacent
    # streaks, blade and horizon. Fit the point and angle on these
    # same detections, independent of the renderer's predicted peak.
    search = (abs(x + 243) < 23.) & (abs(y - 136) < 12.)
    area = ((.894 * (x + 241) + .448 * (y - 136.5)) / 23.) ** 2
    area += ((-.448 * (x + 241) + .894 * (y - 136.5)) / 5.) ** 2
    rows, data, crops = [], [], []
    streams = [compare.film(source, 118)] + [compare.film(path, 0) for path in games]
    masks = [compare.support(135), compare.support(0)]
    for i, frames in enumerate(zip(*streams, strict=True)):
        row = poses[i]
        view = np.column_stack((Rotation.from_rotvec(row[6:9]).as_matrix(), row[9:12]))
        uv = acrylic.project(points, view.astype("f"))
        mask = masks[i < 135]
        sky = cv.erode(np.uint8(labels[i] == 0) & mask[::4, ::4], None, iterations=4)
        visible = cv.remap(sky, (uv - 1.5) / 4., None, cv.INTER_NEAREST) != 0
        if not (search & visible).any():
            continue
        q = directions(row, p, gu, gv)
        v, u, peak = crest(frames[0], uv, search & visible)
        if peak > 6.:
            rows.append([i, *q[v, u], *points[v, u], *uv[v, u]])
        # Centre a common native crop on the predicted event. Require a
        # complete, unobstructed aperture. Neither movie selects frames.
        along = q @ AXIS
        across = q @ [-AXIS[1], AXIS[0]]
        loss = area + (along / .004) ** 2 + ((across - .246) / .064) ** 2
        v, u = np.unravel_index(loss.argmin(), loss.shape)
        if loss[v, u] >= 2.:
            continue
        cx, cy = np.rint(uv[v, u]).astype(int)
        if not (48 <= cx <= 1872 and 40 <= cy <= 1040):
            continue
        patch = np.s_[cy - 40:cy + 40, cx - 48:cx + 48]
        if not mask[patch].all():
            continue
        region = labels[i, (cy - 32) // 4:(cy + 32) // 4, (cx - 40) // 4:(cx + 40) // 4]
        if region.any():
            continue
        rows_here = []
        for frame in frames:
            tile = frame[patch]
            levels = tile @ veil.LUMA
            hp = cv.GaussianBlur(levels, (9, 9), 1.3) - cv.GaussianBlur(levels, (0, 0), 9.5)
            _, peak, _, pos = cv.minMaxLoc(hp[24:-24, 30:-30])
            d = cv.absdiff(tile[28:-28, 36:-36], frames[0][patch][28:-28, 36:-36])
            rows_here.append([i, *pos, peak, d.mean()])
        data.append(rows_here)
        if chips is not None and i % 30 == 0:
            crops.append(np.hstack([frame[patch] for frame in frames]))
    if crops:
        cv.imwrite(str(chips), np.vstack(crops))
    return np.array(rows), np.array(data)


def subsets(frames):
    train = np.isin(frames // 30 + 118, compare.FIT)
    held = np.isin(frames // 30, veil.HOLD)
    return dict(fit=train, held=held, extra=~(train | held), all=frames >= 0)


def tracking(rows, poses):
    split = subsets(rows[:, 0])
    q, points, uv = rows[:, 1:3], rows[:, 3:6], rows[:, 6:]
    row = poses[rows[:, 0].astype(int)].astype(float)
    r = Rotation.from_rotvec(row[:, 6:9])

    def residual(point):
        x, y, rho = point
        p = r.apply([x, y, 1.]) + rho * row[:, 9:12]
        return [959.5, 539.5] + 1575 * p[:, :2] / p[:, 2:] - uv

    fit = split["fit"]
    # Fit inverse range, allowing a directional source at infinity.
    # Also give the point hypothesis access to every detection.
    x, y, z = np.median(points[fit], axis=0)

    def point(g):
        return least_squares(lambda p: residual(p)[g].ravel(), np.array([x, y, 1.]) / z,
                             bounds=([-np.inf, -np.inf, 0.], np.inf), loss="soft_l1").x

    angle = np.median(np.arctan2(-q[fit, 0], q[fit, 1]))
    along = 1000 * q @ [np.cos(angle), np.sin(angle)]
    fit_point = point(fit)
    all_point = point(split["all"])
    miss = np.linalg.norm(residual(fit_point), axis=1)
    pooled = np.linalg.norm(residual(all_point), axis=1)
    print(f"Groove axis {np.degrees(angle):.3f} degrees."
          f" Inverse depth (fit, pooled) {fit_point[2]:.3f}, {all_point[2]:.3f} per metre.")
    for name, g in split.items():
        print(f"{name:6s} {g.sum():3d} peaks. Median static miss {np.median(miss[g]):5.2f} px"
              f" (pooled {np.median(pooled[g]):5.2f} px)."
              f" Along-groove change {np.sqrt(np.mean(along[g] ** 2)):6.3f} mrad RMS.")


def report(data, games):
    pilot = data[:, 0]
    for j, game in enumerate(games, 1):
        print(game)
        y = data[:, j]
        miss = np.linalg.norm(y[:, 1:3] - pilot[:, 1:3], axis=1)
        error = y[:, 3] - pilot[:, 3]
        for name, g in subsets(pilot[:, 0]).items():
            pairs = g[1:] & g[:-1] & (np.diff(pilot[:, 0]) == 1)
            print(f"{name:6s} {g.sum():3d} clear. RGB MAE {y[g, 4].mean():6.3f}."
                  f" Median offset {np.median(miss[g]):5.2f} px."
                  f" Peak MAE {np.abs(error[g]).mean():6.3f}."
                  f" Delta MAE {np.abs(np.diff(error)[pairs]).mean():6.3f}.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("classes", type=Path)
    parser.add_argument("game", type=Path, nargs="+")
    parser.add_argument("--chips", type=Path)
    args = parser.parse_args()
    cv.setNumThreads(1)
    poses = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(compare.FRAMES, 16)
    labels = np.memmap(args.classes, "u1", "r").reshape(compare.FRAMES, 270, 480)
    rows, data = survey(args.source, args.game, labels, poses, args.chips)
    tracking(rows, poses)
    report(data, args.game)


if __name__ == "__main__":
    main()
