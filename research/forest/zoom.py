"""Measure stability of fixed angular patches as magnification changes."""

import argparse
from pathlib import Path

import numpy as np


def magnification(t):
    def ease(u):
        u = max(0.0, min(1.0, u))
        return u * u * (3 - 2 * u)

    return 6 ** (ease((t - 0.25) / 3) - ease((t - 3.75) / 3))


def averages(rgb, xx, yy):
    # A bilinear integral evaluated at the real cell boundaries retains
    # fractional pixels under zoom. Each rectangle measures the same rays
    # as the corresponding rectangle in the previous frame.
    y = (
        rgb[:, :, 0].astype(np.float32) * 0.2126
        + rgb[:, :, 1] * np.float32(0.7152)
        + rgb[:, :, 2] * np.float32(0.0722)
    )
    I = np.zeros((y.shape[0] + 1, y.shape[1] + 1), np.float64)
    np.cumsum(y, dtype=np.float64, axis=0, out=I[1:, 1:])
    np.cumsum(I, axis=1, out=I)

    def ix(a):
        b = a.astype(int)
        return b, a - b

    x, u = ix(xx)
    y, v = ix(yy[:, None])
    a = (1 - u) * I[y, x] + u * I[y, x + 1]
    b = (1 - u) * I[y + 1, x] + u * I[y + 1, x + 1]
    area = (1 - v) * a + v * b
    return np.diff(np.diff(area, axis=0), axis=1) / (np.diff(xx) * np.diff(yy)[:, None])


def measure(path, width):
    height = width * 9 // 16
    stream = np.memmap(path, np.uint8, "r").reshape(-1, height, width, 4)
    if len(stream) % 7:
        raise ValueError("Expected seven seconds")
    rate = len(stream) // 7
    grey = []
    for i, img in enumerate(stream):
        m = magnification(i / rate)
        # 16x9 patches spanning the central 16% of the original field.
        xx = np.linspace(-0.08, 0.08, 17) * width * m + width * 0.5
        yy = np.linspace(-0.08, 0.08, 10) * height * m + height * 0.5
        grey.append(averages(img, xx, yy))
    grey = np.array(grey)
    delta = grey[1:] - grey[:-1]
    # Remove the frame-wide step caused by automatic exposure.
    local = delta - np.median(delta, axis=(1, 2), keepdims=True)
    mid = len(grey) // 2
    hyst = grey[1:mid] - grey[:mid:-1]

    def report(name, d):
        print(name, " ".join(f"{n:.3f}" for n in np.percentile(abs(d), [50, 95, 99, 99.9, 100])))

    print(path.name, width, rate, "Hz. Median, p95, p99, p99.9, maximum Y' codes")
    report("raw", delta)
    report("local", local)
    report("return (incl. exposure)", hyst)
    i, j, k = np.unravel_index(abs(local).argmax(), local.shape)
    print(f"worst at {i / rate:.3f} s, row {j}, column {k}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("width", type=int)
    cli.add_argument("source", type=Path, nargs="+")
    args = cli.parse_args()
    for path in args.source:
        measure(path, args.width)
