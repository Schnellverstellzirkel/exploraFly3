"""Check port acrylic transport at native sample positions in the approach."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation

from research.traveler import bond, compare, glaze, screen

PORT = 19  # Clear side opening, no cabin edges, from survey-gaps.
FIT = (0, 132, 260, 336, 390, 452, 460, 465, 472, 565, 669, 777, 852, 862, 872)
PROBES = (90, 185, 305, 456, 467, 469, 476, 505, 600, 705, 820, 842, 858, 865, 868, 880, 899)


def section():
    rail = glaze.lip(Path("engine/traveler_sections.inc"))
    points = screen.spline(rail, np.arange(0.0, 11.91, 0.02))
    basis = np.stack((glaze.right, glaze.up, glaze.normal), axis=1)
    x, y, depth = (1000.0 * (points - glaze.bend) @ basis).T
    valid = (y >= -250.0) & (y <= -65.0)
    slope, offset = np.polyfit(y[valid], x[valid], 1)
    width = np.std(x[valid] - slope * y[valid])
    print(f"Lower post x = {slope:.4f} y {offset:+.2f} mm, SD {width:.2f} mm")
    print(f"Depth {depth[valid].mean():.2f} mm, SD {depth[valid].std():.2f} mm")


def apertures(labels):
    """Same aperture cells for every build. No edge or colour matching."""
    rows = np.fromfile("assets/kerrville.track", "<f4").reshape(compare.FRAMES, 16)
    view = Rotation.from_euler("ZXY", rows[:, 3:6] * [-1, 1, 1])
    sun = np.array([-0.34, 0.90, 0.39])
    axis = view.inv().apply(sun / np.linalg.norm(sun))
    support = [compare.support(k)[::4, ::4] > 0 for k in (135, 0)]
    for i, frame in enumerate(labels):
        y, x = np.where((frame == PORT) & support[i < 135])
        ray = np.column_stack((4 * x + 2 - 960, np.full_like(x, 1575), 540 - 4 * y - 2))
        ray = ray / np.linalg.norm(ray, axis=1, keepdims=True)
        elevation = np.rad2deg(np.arcsin(view[i].apply(ray)[:, 2]))
        angle = np.rad2deg(np.arccos(np.clip(ray @ axis[i], -1, 1)))
        masks = {
            "port": np.ones_like(angle, bool),
            "ground": elevation < 0.0,
            "sky": elevation >= 0.0,
            "core": angle < 12.0,
            "halo": (angle >= 12.0) & (angle < 22.0),
            "wide": angle >= 22.0,
            "upper": (elevation > 1.2) & (elevation < 3.8),
            "lower": (elevation < -1.2) & (elevation > -3.8),
        }
        yield y, x, masks


def survey(paths, labels):
    # One angular measurement per 4 x 4 cell. Aggregate absolute
    # differences before combining samples. Keep all sixteen pixels.
    streams = [compare.film(paths[0], 118), *map(bond.export, paths[1:])]
    old = np.zeros((*labels.shape[1:], 16, len(paths)), "f")
    seen = np.zeros(labels.shape[1:], bool)
    dy, dx = np.indices((4, 4))
    index = (dy * compare.WIDTH + dx).reshape(1, -1)
    stats = {}
    for (y, x, groups), *frames in zip(apertures(labels), *streams, strict=True):
        locations = 4 * (y * compare.WIDTH + x)[:, None] + index
        pixels = np.stack([a.reshape(-1, 3)[locations] for a in frames], axis=2).astype("f")
        level = pixels @ bond.LUMA
        rgb = pixels.mean(1)
        absolute = abs(pixels - pixels[:, :, :1]).mean((1, 3))
        pairs = seen[y, x]
        delta = level - old[y, x]
        temporal = abs(delta - delta[:, :, :1]).mean(1)
        old[y, x] = level
        seen.fill(False)
        seen[y, x] = True
        for key, keep in groups.items():
            both = pairs & keep
            row = np.column_stack(
                (
                    np.full(len(paths), keep.sum()),
                    absolute[keep].sum(0, dtype=float),
                    np.full(len(paths), both.sum()),
                    temporal[both].sum(0, dtype=float),
                    rgb[keep].sum(0, dtype=float)[:, ::-1],
                )
            )
            stats.setdefault(key, []).append(row)
    return {name: np.array(values) for name, values in stats.items()}


def show(a):
    return " ".join(f"{n:7.3f}" for n in a)


def report(stats):
    f = np.arange(compare.FRAMES)
    glance = (f >= 458) & (f <= 478)
    held = ((f // 30) % 3 == 1) | (glance & (f % 2 == 1))
    held &= ~np.isin(f, FIT + PROBES)
    for split, frames in (
        ("All", f >= 0),
        ("Fit", np.isin(f, FIT)),
        ("Probes", np.isin(f, PROBES)),
        ("Held", held),
        ("Glance", glance),
        ("Outside", (f < 440) | (f >= 490)),
    ):
        print(split, frames.sum(), "frames")
        both = frames & np.r_[False, frames[:-1]]
        for key, rows in stats.items():
            data = rows[frames].sum(0)
            if not data[0, 0]:
                continue
            error = data[1:, 1] / data[1:, 0]
            avg = data[:, 4:] / data[:, :1]
            y = avg @ bond.LUMA[::-1]
            pairs = rows[both].sum(0)
            motion = show(pairs[1:, 3] / pairs[1:, 2]) if pairs[0, 2] else "  -"
            print(
                f"{key:7} {16 * data[0, 0]:9.0f} px RGB {show(error)}"
                f"  temporal Y {motion}  mean Y {show(y)}"
            )
            if key in ("ground", "sky"):
                print("  Source minus render RGB", *(show(row) for row in avg[0] - avg[1:]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path, nargs="+")
    parser.add_argument("--classes", type=Path, required=True, help="Output of survey-gaps")
    args = parser.parse_args()
    cv.setNumThreads(1)
    labels = np.memmap(args.classes, "u1", "r").reshape(compare.FRAMES, 270, 480)
    section()
    report(survey([args.reference, *args.game], labels))
