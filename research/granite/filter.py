"""Measure trilinear footprint and motion errors using the shipped slope map.

Run from the root with zstd, NumPy and SciPy. These tests are in the
material plane. The renderer test in build/geology covers projection,
lighting and combinations with other layers.
"""

import subprocess
import numpy as np
from scipy import ndimage


def levels():
    raw = subprocess.check_output(["zstd", "-qcd", "assets/strata.mat.zst"])
    start = 0
    for level in range(11):
        n = 1024 >> level
        size = 4*n*n
        value = np.frombuffer(raw, np.uint8, size, offset=start).reshape(n, n, 4)
        yield value[:, :, :2]*(2./255.)-1.
        start += size


def sample(texture, uv, lod):
    m = int(np.clip(np.floor(lod), 0, 9))
    w = np.clip(lod-m, 0., 1.)

    def bilinear(d):
        xy = (uv*d.shape[0]-.5).T
        return np.stack([ndimage.map_coordinates(chan, xy, order=1, mode="grid-wrap")
                         for chan in d.transpose(2, 0, 1)], axis=1)

    return bilinear(texture[m])*(1-w) + bilinear(texture[m+1])*w


def reference(texture, uv, width, n=6):
    x = (np.arange(n)+.5)/n-.5
    i, j = np.meshgrid(x, x)
    offsets = np.stack([i, j], axis=-1).reshape(1, -1, 2)
    positions = uv[:, None, :] + offsets*width/1024.
    slopes = sample(texture, positions.reshape(-1, 2), np.log2(width/n))
    return slopes.reshape(len(uv), -1, 2).mean(axis=1)


def rms(x):
    return np.sqrt(np.mean(np.sum(x*x, axis=-1)))


if __name__ == "__main__":
    texture = list(levels())
    uv = np.random.default_rng(1284).random((4096, 2))
    print("span pitch bias gradient-error motion-error magnitude")
    for span, original, shift in [(177., .085, .43), (1127., .445, .90)]:
        for pitch in [1., 2., 3., 4., 6., 8., 12.]:
            width = 1024*pitch/span
            move = uv + np.array([.25*width/1024., 0.])
            target = reference(texture, uv, width)
            shifted = reference(texture, move, width) - target
            t = np.clip((pitch-.55)/1.65, 0., 1.)
            for bias in [original, original-shift*t*t*(3.-2.*t)]:
                lod = np.log2(width) + bias
                start = sample(texture, uv, lod)
                end = sample(texture, move, lod)
                print(int(span), int(pitch), round(bias, 3),
                      round(rms(start-target), 4), round(rms(end-start-shifted), 4),
                      round(rms(start), 4))
