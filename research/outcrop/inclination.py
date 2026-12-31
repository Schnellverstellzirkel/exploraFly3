"""Audit range continuity and signed inclination in the ten Vulkan wall stations."""

import argparse
from pathlib import Path

import numpy as np

# Match scan.cpp, in order. Yaw is immaterial for the vertical component.
DIPS = (14, 10, 10, 11, 13, 11, 12, 13, 14, 15)


def inspect(path):
    counts = np.zeros(6, dtype=np.int64)
    with path.open("rb") as stream:
        for dip in DIPS:
            w, h, focal, near, stand = map(float, stream.readline().split())
            width, height = int(w), int(h)
            depth = np.fromfile(stream, dtype="<f4", count=width * height).reshape(height, width)
            counts[0] += depth.size
            counts[1] += np.count_nonzero(~np.isfinite(depth) | (depth < near / 800))
            # The view is right, forward, up. A 3x3 central difference on
            # reconstructed xyz estimates the normal facing the scanner.
            iy, ix = np.mgrid[1 : height - 1 : 4, 1 : width - 1 : 4]

            def point(x, y, depth=depth, near=near, w=w, h=h, focal=focal):
                a = near / np.maximum(depth[y, x].astype(float), 1.0e-10)
                return np.stack(
                    (a * (x + 0.5 - 0.5 * w) / focal, a, a * (0.5 * h - y - 0.5) / focal), axis=-1
                )

            p = point(ix, iy)
            r, l, t, b = point(ix + 1, iy), point(ix - 1, iy), point(ix, iy - 1), point(ix, iy + 1)
            normal = np.cross(r - l, t - b)
            area = np.linalg.norm(normal, axis=-1)
            # Ignore a jump >5 footprints in any direction. This keeps
            # occlusion edges from manufacturing apparent undercuts.
            valid = (p[..., 1] > 0.4 * stand) & (p[..., 1] < 1.6 * stand) & (area > 1e-10)
            for q in (r, l, t, b):
                valid &= np.abs(p[..., 1] - q[..., 1]) < 5 * p[..., 1] / focal
            a = np.radians(dip)
            up = normal[valid, 2] * np.cos(a) - normal[valid, 1] * np.sin(a)
            counts[2] += up.size
            counts[3:] += (up[:, None] < -area[valid, None] * np.sin(np.radians([0, 10, 30]))).sum(
                axis=0
            )
        if stream.read(1):
            raise ValueError(f"{path} contains extra sweeps")
    print(
        f"{path.name}: {counts[1]}/{counts[0]} distant or missing, {counts[2]} retained, "
        f"past vertical 0°/10°/30° {100.0 * counts[3:] / counts[2]} %"
    )
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sweeps", type=Path, nargs="+")
    for sweep in parser.parse_args().sweeps:
        inspect(sweep)
