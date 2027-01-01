"""Track cabin-relative acrylic regions and native glints in the 930-frame approach."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

if __package__:
    from . import compare, glaze, veil
else:
    import compare
    import glaze
    import veil


MARKS = .001 * np.array([[64.5, -172.3], [467.5, -319.3], [514.3, -262.8]])


def side_points():
    """Survey patches in the measured cabin frame. One sample per 0.5 mm."""
    patches = iter(glaze.patches())
    _, side, clear = next(patches)
    _, _, wipe = next(patches)
    _, lip, edge = next(patches)
    local = 1000. * (side - glaze.bend) @ np.column_stack((glaze.right, glaze.up))
    x, y = local.transpose(2, 0, 1)
    arc = clear & (abs(x + 54) < 10.) & (abs(y + 13) < 6.)
    for points, masks in ((side, dict(side=clear, wipe=wipe, arc=arc)), (lip, dict(lip=edge))):
        yield np.float32(points[..., [0, 2, 1]] * [1, -1, 1]), masks


def project(points, matrix):
    p = cv.transform(points, matrix)
    return np.float32([959.5, 539.5]) + 1575 * p[..., :2] / p[..., 2:]


def flecks(images, centres, mask):
    """Allow an 8 px pose error for peak measurements. Also score unshifted patches."""
    result = np.full((len(centres), len(images), 2), np.nan)
    for k, (x, y) in enumerate(np.rint(centres).astype(int)):
        if x < 18 or y < 18 or x + 18 >= mask.shape[1] or y + 18 >= mask.shape[0]:
            continue
        area = np.s_[y - 18:y + 19, x - 18:x + 19]
        if not mask[area].all():
            continue
        target = images[0][area][10:-10, 10:-10]
        for j, im in enumerate(images):
            panel = im[area]
            y709 = panel @ veil.LUMA
            peak = cv.GaussianBlur(y709, (0, 0), .7) - cv.GaussianBlur(y709, (0, 0), 3.)
            rgb = cv.absdiff(target, panel[10:-10, 10:-10])
            result[k, j] = peak[10:-10, 10:-10].max(), rgb.mean()
    return result


def halo(images, row, labels, support):
    """Port aperture, 2 × 2 pixels at the centre of each survey cell."""
    y, x = np.nonzero(labels == 19)
    u, v = 4 * x + 2, 4 * y + 2
    valid = support[v, u] != 0
    u, v = u[valid], v[valid]
    d = np.column_stack((u - 960, np.full_like(u, 1575), 540 - v))
    ray = d / np.linalg.norm(d, axis=1, keepdims=True)
    sun = np.array([-.34, .90, .39])
    world = Rotation.from_euler("ZXY", row[3:6] * [-1, 1, 1])
    lamp = world.inv().apply(sun / np.linalg.norm(sun))
    gamma = np.rad2deg(np.arccos(np.clip(ray @ lamp, -1., 1.)))
    # Track storage is right, down, forward. Compare the changes in
    # propagation direction in the pane's right/up basis.
    head = Rotation.from_rotvec(row[[6, 8, 7]] * [1, 1, -1])
    q = (lamp - ray) @ head.apply([glaze.right, glaze.up]).T
    angle = np.rad2deg(np.arctan2(q[:, 1], q[:, 0]))
    rgb = np.stack([.25 * (im[v, u].astype("f") + im[v - 1, u]
                           + im[v - 1, u - 1] + im[v, u - 1]) for im in images])
    luma = rgb @ veil.LUMA
    error = abs(rgb - rgb[0]).mean(-1)
    aperture = (gamma >= 3.) & (gamma < 11.)
    masks = [(gamma >= 3.) & (gamma < 4.), (gamma >= 4.) & (gamma < 6.), aperture,
             aperture & (angle >= 0.) & (angle < 20.),
             aperture & (angle >= 80.) & (angle < 100.)]
    return np.array([[np.full(len(images), m.sum()), luma[:, m].sum(1),
                      error[:, m].sum(1), (luma[:, m] > 250.).sum(1)] for m in masks])


def compare_panels(paths, labels):
    rows = np.fromfile("assets/kerrville.track", dtype="<f4").reshape(compare.FRAMES, 16)
    charts = list(side_points())
    points = veil.sheet_points(MARKS)
    rotations = Rotation.from_rotvec(rows[:, 6:9]).as_matrix()
    streams = [compare.film(path, 0 if i else 118) for i, path in enumerate(paths)]
    borders = [compare.support(135), compare.support(0)]
    previous, panels, marks, angles = {}, {}, [], []
    for i, frames in enumerate(zip(*streams, strict=True)):
        matrix = np.float32(np.column_stack((rotations[i], rows[i, 9:12])))
        support = borders[i < 135]
        centres = project(points[:, None], matrix)[:, 0]
        marks.append(flecks(frames, centres, support))
        if labels is not None:
            angles.append(halo(frames, rows[i], labels[i], support))
        for j, (chart, masks) in enumerate(charts):
            uv = project(chart, matrix)
            keep = cv.remap(support, uv, None, cv.INTER_LINEAR)
            keep = cv.erode(keep, np.ones((9, 9), np.uint8)) == 255
            rgb = np.stack([cv.remap(im, uv, None, cv.INTER_LINEAR) for im in frames])
            y = rgb @ veil.LUMA
            delta = np.stack([v - cv.GaussianBlur(v, (0, 0), 4.) for v in y])
            old, valid = previous.get(j, (y, np.zeros_like(keep)))
            motion = y - old
            previous[j] = y, keep
            errors = np.abs(rgb.astype(np.float32) - rgb[0]).mean(-1)
            for name, region in masks.items():
                m = keep & region
                pair = m & valid
                row = [np.full(len(paths), m.sum()), errors[:, m].sum(1),
                       abs(delta[:, m]).sum(1), np.full(len(paths), pair.sum()),
                       abs(motion[:, pair]).sum(1), abs((motion - motion[0])[:, pair]).sum(1)]
                panels.setdefault(name, []).append(row)
    return np.asarray(marks), {key: np.asarray(v) for key, v in panels.items()}, np.asarray(angles)


def show(v):
    return " ".join(f"{z:6.2f}" for z in v)


def report(marks, panels, angles):
    i = np.arange(len(marks))
    fit = np.isin(i // 30 + 118, compare.FIT)
    held = np.isin(i // 30, veil.HOLD)
    for group, chosen in (("Fit", fit), ("Held", held), ("Extra", ~(fit | held)), ("All", i >= 0)):
        print(group, chosen.sum(), "frames")
        for key, data in panels.items():
            n, error, detail = data[chosen, :3].sum(0)
            pairs, motion, delta = data[chosen & np.r_[False, chosen[:-1]], 3:].sum(0)
            print(f"{key:5} RGB {show(error[1:]/n[1:])}   detail {show(detail/n)}"
                  f"   motion {show(motion/pairs)}   delta error {show(delta[1:]/pairs[1:])}")
        strength, error = marks[..., 0], marks[..., 1]
        for label, part in (("centre", slice(1)), ("pair", slice(1, 3)), ("all", slice(None))):
            signal = strength[:, part]
            keep = chosen[:, None] & np.isfinite(signal[..., 0])
            sample = signal[keep]
            both = keep[1:] & keep[:-1]
            change = np.diff(signal, axis=0)[both]
            mae = abs(sample[:, 1:] - sample[:, :1]).mean(0)
            print(f"{label:6} {len(sample):4} glints   strength {show(sample.mean(0))}"
                  f"   error {show(mae)}   motion {show(abs(change).mean(0))}"
                  f"   RGB {show(error[:, part][keep][:, 1:].mean(0))}")
    if angles.size:
        groups = [("Fit", fit), ("Held", held), ("Extra", ~(fit | held)),
                  ("Late", abs(i - 870) <= 16)]
        for group, chosen in groups:
            for name, row in zip(("3-4", "4-6", "3-11", "along", "across"), angles[chosen].sum(0)):
                count, luma, error, hot = row
                if count[0] > 0:
                    print(f"{group:5} {name:6} {int(count[0]):7}   Y {show(luma/count)}"
                          f"   RGB {show(error[1:]/count[1:])}   hot % {show(100*hot/count)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path, nargs="+")
    parser.add_argument("--classes", type=Path, help="Optional output of survey-gaps")
    args = parser.parse_args()
    cv.setNumThreads(1)
    paths = [args.reference, *args.game]
    print(*paths)
    labels = None
    if args.classes:
        labels = np.memmap(args.classes, "u1", "r").reshape(compare.FRAMES, 270, 480)
    report(*compare_panels(paths, labels))
