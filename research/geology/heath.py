"""Stand-scale height experiment, independent of terrain and camera."""

import numpy as np
from scipy import ndimage as ndi

SPAN = 32.0


def habitat(n=256, seed=7431, scale=1.0, density=0.80, growth=1.09, cluster=1.2):
    rng = np.random.default_rng(seed)
    z = np.zeros((n, n), "f")

    def stamp(x, y, r, w, h, ang):
        x *= n / SPAN
        y *= n / SPAN
        r *= n / SPAN
        left = int(np.floor(x - r))
        right = int(np.ceil(x + r))
        bottom = int(np.floor(y - r))
        top = int(np.ceil(y + r))
        i, j = np.ogrid[bottom : top + 1, left : right + 1]
        a = np.cos(ang)
        b = np.sin(ang)
        u = ((j - x) * a + (i - y) * b) / r
        v = ((i - y) * a - (j - x) * b) / (w * r)
        H = h * np.maximum(0.0, 1 - u * u - v * v) ** 0.67
        idx = (i % n, j % n)
        z[idx] = np.maximum(z[idx], H)

    def shoot(x, y, h, t):
        r = h * rng.uniform(0.85, 1.52) * scale / growth
        w = rng.uniform(0.61, 0.93)
        stamp(x, y, r, w, 0.78 * h, t)
        # Multiple terminal clusters sharing the same root
        for j in range(13):
            ang = rng.random() * np.pi * 2.0
            d = np.sqrt(rng.random()) * 0.97
            a = r * d * np.cos(ang)
            b = w * r * d * np.sin(ang)
            u = x + a * np.cos(t) - b * np.sin(t)
            v = y + b * np.cos(t) + a * np.sin(t)
            width = rng.uniform(0.26, 0.55) * r
            H = (1.0 - 0.52 * d * d) * h * rng.uniform(0.8, 1.2)
            stamp(u, v, width, rng.uniform(0.55, 0.95), H, t + ang)

    # A parent renews at lower heights around the established stem.
    for rate, lo, hi in ((0.058, 0.62, 1.45), (0.16, 0.27, 0.68), (0.42, 0.12, 0.32)):
        for _ in range(round(SPAN**2 * rate * density / scale**2)):
            x, y = rng.random(2) * SPAN
            t = rng.random() * np.pi
            h = rng.uniform(lo, hi) ** 1.05
            shoot(x, y, h * growth, t)
            for _ in range(rng.poisson(2.4 * cluster)):
                u, v = rng.normal(size=2) * h * 1.35 * scale
                shoot(x + u, y + v, h * rng.uniform(0.32, 0.82) * growth, t + rng.normal() * 0.6)
    return z + 0.064


def estimate(z):
    # Approximate the 0.5 m support of the height observations
    p = SPAN / z.shape[0]
    h = ndi.gaussian_filter(z, 0.18 / p, mode="wrap")

    def semivar(t):
        k = round(t / p)
        return np.sqrt(np.mean((h - np.roll(h, k, 1)) ** 2) * 0.5)

    print(
        "height",
        np.round(np.percentile(h, [25, 50, 75, 90]), 3),
        "lag",
        np.round([semivar(l) for l in [1.0, 2.0, 3.0, 5.0]], 3),
        "relief",
        np.round(
            [
                np.mean(f(h, round(3.5 / p), mode="wrap"))
                for f in (ndi.minimum_filter, ndi.maximum_filter)
            ],
            3,
        ),
    )


def response(z):
    # Project a diffuse lobe through the height horizons. Store its
    # energy and tangent first moment so the mip chain remains linear.
    n = len(z)
    p = SPAN / n
    smooth = ndi.gaussian_filter(z, 0.47, mode="wrap")
    dx = np.roll(smooth, 1, 1) - np.roll(smooth, -1, 1)
    dy = np.roll(smooth, 1, 0) - np.roll(smooth, -1, 0)
    nz = 2.0 * p / np.sqrt((2.0 * p) ** 2 + dx * dx + dy * dy)
    slopes = (dx / (2.0 * p), dy / (2.0 * p))
    row, col = np.indices(z.shape, dtype="f")
    total = np.zeros((4, n, n), "f")
    for angle in np.linspace(0, 2 * np.pi, 24, endpoint=False):
        x, y = np.cos(angle), np.sin(angle)
        d = slopes[0] * x + slopes[1] * y
        m = np.maximum(0.0, -d)
        for radius in np.geomspace(1, 4.0 / p, 19):
            u, v = col + x * radius, row + y * radius
            h = ndi.map_coordinates(z, [v, u], order=1, mode="grid-wrap")
            m = np.maximum(m, (h - z) / (radius * p))
        c = 1.0 / np.sqrt(1.0 + m * m)
        s = c * m
        radial = nz * (d * (2.0 - 3.0 * s + s**3) + c**3)
        total[0] += radial * x
        total[1] += radial * y
        total[2] += nz * (d * c**3 + 1.0 - s**3)
        total[3] += nz * (d * (np.pi / 2.0 - np.arctan(m) - s * c) + c * c)
    # Irradiance and unnormalised bent axis. Multiply by 3 / (2 pi)
    # to recover the normal of an open horizontal surface.
    a = total / 24
    return a


def write(z, path):
    import subprocess

    data = response(z)
    print(
        "lobe",
        np.percentile(data, [2, 10, 50, 90, 98], axis=(1, 2)).round(3),
        "mean",
        data.mean((1, 2)),
    )
    # Higher growth collects more light when the bottom is hidden.
    # Square-root height represents thinner shoots at the same precision.
    packed = np.stack(
        [128 + 127 * data[0], 128 + 127 * data[1], 255 * data[3], 182 * np.sqrt(z)], -1
    )
    blocks = []
    while True:
        blocks.append(np.rint(packed).clip(0, 255).astype("u1").tobytes())
        n = len(packed)
        if n == 1:
            break
        packed = packed.reshape(n // 2, 2, n // 2, 2, 4).mean(axis=(1, 3))
    buf = b"".join(blocks)
    print("bytes", len(buf))
    subprocess.run(
        ["zstd", "-q", "-15", "--single-thread", "-f", "-o", path, "-"], input=buf, check=True
    )


if __name__ == "__main__":
    import sys

    z = habitat()
    estimate(z)
    write(z, sys.argv[1])
