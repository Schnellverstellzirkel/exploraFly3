"""Compare projected slopes with a separate half-metre DTM export. See footprint.md."""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import outcrop
from compare_bands import checksites
from scipy import ndimage

# Each entry specifies terrain region, surveyed window centre in metres,
# colour probe stride and the actual Vulkan camera to reproduce.
hold = {label: (name, x, y, 1) for name, label, x, y in checksites}
crag = ("fjord", 4360, -15040, 2)
shots = {
    "waterline": (
        crag,
        "290.91720 -18738.34364 25.61336 83.702405 1.540550 -0.776558 193.1 51.4 35.301003 2194 168 9.35 758",
    ),
    "on-axis": (
        crag,
        "290.91720 -18738.34364 25.61336 47.71912 9.41393 0 193.1 51.4 25.2 1536 168 9.35 864",
    ),
    "hoven": (
        ("olden", 6840, 13260, 2),
        "6770.939783989161 18286.873131365515 997.0 178.93207964426867 -1.3440550905592459 0.7069661153349988 254.52186354686972 33.67107561296735 37.3 1536 168 9.35 864",
    ),
    "knoll": (
        hold["knoll"],
        "1922.03905 -15792.86444 1316.43661 92 -8 -6 183 48 39.4 768 168 9.35 432",
    ),
    "strand": (
        hold["strand"],
        "-1618.26271 1774.49925 1947.4009 -104 -8 -6 183 48 30 960 168 9.35 540",
    ),
    "esk": (hold["esk"], "11724.3835 603.42072 4918.81521 172 -57 -6 183 48 36 832 168 9.35 468"),
    "overlook": (
        hold["overlook"],
        "-7941.74927 -1701.78606 2513.75535 34 -27 -6 183 48 42.1 896 168 9.35 504",
    ),
}


def unit(x):
    return x / np.maximum(np.linalg.norm(x, axis=-1, keepdims=True), 1.0e-12)


def dot(a, b):
    return (a * b).sum(axis=-1)


def reference(raster, xy, v, pixel, right, up):
    """Pull the pixel onto a tangent estimated independently from the DTM."""

    def sample(field, offset=0.0):
        return ndimage.map_coordinates(field, (xy + offset).T[::-1], order=1, mode="nearest")

    initial = unit(
        np.column_stack(
            [
                -2 * sample(ndimage.gaussian_filter(raster, 4, order=(0, 1))),
                -2 * sample(ndimage.gaussian_filter(raster, 4, order=(1, 0))),
                np.ones(len(xy)),
            ]
        )
    )
    dy, dx = np.gradient(raster, 0.5)

    def integrate(normal, size):
        c = np.maximum(0.12, dot(normal, v))

        def axis(a):
            return (a[:2] - v[:, :2] * (dot(normal, a) / c)[:, None]) * (2 * pixel[:, None])

        u, w = axis(right), axis(up)
        gradient = np.zeros_like(normal)
        steps = (np.arange(size) + 0.5) / size - 0.5
        for i in steps:
            for j in steps:
                offset = i * u + j * w
                gradient[:, 0] -= sample(dx, offset)
                gradient[:, 1] -= sample(dy, offset)
        gradient[:, 2] = size * size
        return unit(gradient)

    target = integrate(integrate(initial, 5), 9)
    visible = (dot(target, v) > 0.18) & (dot(initial, v) > 0.18)
    return target, visible


def measure(label, path, rerun):
    (region, x, y, step), camera = shots[label]
    stem = path / label
    if rerun:
        subprocess.run(
            [
                "build/color-probe",
                "vatn" if region == "fjord" else region,
                stem,
                "--support",
                "--stride",
                str(step),
                "--look",
                *camera.split(),
            ],
            check=True,
        )
    ex, ey, _ez, az, el, bank, _, _, angle, width, _, _, height = map(float, camera.split())
    rows, cols = int(height) // step, int(width) // step
    q = np.memmap(stem.with_suffix(".f32"), mode="r", dtype="<f4").reshape(rows, cols, 32)
    az, el, bank = np.radians([az, el, bank])
    f = np.array([np.sin(az) * np.cos(el), np.cos(az) * np.cos(el), np.sin(el)])
    r = np.array([np.cos(az), -np.sin(az), 0.0])
    r = r * np.cos(bank) - np.cross(r, f) * np.sin(bank)
    up = np.cross(r, f)
    # Probe indices are at step // 2, including when step is even.
    yy, xx = np.mgrid[:rows, :cols] * step + step // 2 + 0.5
    scale = 2 * np.tan(np.radians(angle) * 0.5) / height
    v = -unit(f + ((xx - 0.5 * width)[..., None] * r + (0.5 * height - yy)[..., None] * up) * scale)
    delta = [ex - x, ey - y] - q[..., 7:8] * v[..., :2]
    # Restrict the comparison to unwarped terrain with full grade coverage.
    radius = 512 if step == 2 else 360
    keep = (
        (abs(delta).max(axis=-1) < radius - 50)
        & (q[..., 15] > 0.99)
        & (q[..., 31] > 100.0)
        & (q[..., 28] < 0.1)
        & (q[..., 29] < 0.06)
        & (q[..., 19] < 0.0001)
        & (q[..., 27] > 0.9999)
    )
    samples = q[keep].astype(float)
    if not len(samples):
        raise ValueError(f"{label} has no supported pixels")
    ox, oy, offset, _ = outcrop.sites[region]
    size = radius * 2 + (0.5 if step == 1 else 0)
    chart = "waterline" if label == "on-axis" else label
    raster = outcrop.read(
        f"slope_{chart}", ox + x - radius, oy + y - radius, offset, size, size, 0.5
    )
    pixel = -samples[:, 30] * dot(v[keep], f)
    target, visible = reference(raster, (delta[keep] + radius) * 2, v[keep], pixel, r, up)
    t = np.clip((6.0 - samples[:, 30]) / 4.6, 0.0, 1.0)
    w = (t * t * (3.0 - 2.0 * t))[:, None]
    coarse = samples[:, 16:19]
    fine = samples[:, 24:27]
    legacy = unit(coarse + w * (fine - coarse))

    def report(g):
        e = np.rad2deg(np.arccos(np.clip(dot(unit(g), target)[visible], -1.0, 1.0)))
        median, high = np.percentile(e, [50, 90])
        return f"{median:5.2f}/{high:5.2f}"

    print(
        f"{label:10s} {visible.sum():6d}",
        *(report(g) for g in [coarse, fine, legacy, samples[:, 20:23]]),
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("--render", action="store_true", help="Rebuild the GPU captures")
    args = parser.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    outcrop.root = args.cache
    print("view        samples broad        fine        scalar       projected (p50/p90 degrees)")
    for name in shots:
        measure(name, args.cache, args.render)
