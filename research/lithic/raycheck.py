"""Measure the joint transport approximation against denser, off-axis rays.

After build/strata exports the optional fields, run from the project root
    python3 research/lithic/raycheck.py .cache/geometry.f32
Requires NumPy and zstd. The optional second argument names a talus bake.
"""

from pathlib import Path
import subprocess
import sys

import numpy as np


def levels(path):
    payload = subprocess.check_output(["zstd", "-qcd", path])
    data = np.frombuffer(payload, np.uint8)
    offset = 0
    for i in range(11):
        n = 1024 >> i
        size = 8 * n * n
        yield data[offset:offset+size].reshape(2, n, n, 4).astype("f") / 255.
        offset += size
    if offset != len(data):
        raise ValueError("Unexpected mip chain length")


def horizon(z, u, v, dx, dy):
    # Half-texel spacing out to the 24-texel support of the bake.
    origin = z[v, u]
    slope = np.zeros_like(origin)
    for step in np.arange(.5, 24.01, .5):
        x, y = dx*step, dy*step
        i, j = int(np.floor(x)), int(np.floor(y))
        a, b = x-i, y-j
        ix, iy = (u+i) % 1024, (v+j) % 1024
        jx, jy = (ix+1) % 1024, (iy+1) % 1024
        low = z[iy, ix]*(1-a) + z[iy, jx]*a
        high = z[jy, ix]*(1-a) + z[jy, jx]*a
        slope = np.maximum(slope, (low*(1-b) + high*b - origin)/step)
    return slope


def transport(z, u, v):
    x = .5*(z[v, u-1] - z[v, (u+1) % 1024])
    y = .5*(z[v-1, u] - z[(v+1) % 1024, u])
    c = 1./np.sqrt(1 + x*x + y*y)
    sky = np.zeros_like(c)
    rays = []
    # Mid-bin azimuths differ from every baked direction. Integrate the
    # incident cosine on an equal solid angle grid over the upper hemisphere.
    for phi in (np.arange(24)+.5)*np.pi/12:
        dx, dy = np.cos(phi), np.sin(phi)
        slope = horizon(z, u, v, dx, dy)
        for up in (np.arange(12)+.5)/12:
            r = np.sqrt(1 - up*up)
            lx, ly = r*dx, r*dy
            cosine = np.maximum(0., (x*lx + y*ly + up)*c)
            beam = np.where(r*slope < up, cosine, 0.)
            sky += 2*beam/(12*24)
            rays.append((lx, ly, up, cosine.astype("f"), beam.astype("f")))
    return sky, rays


def error(pred, target):
    delta = pred - target
    return f"{delta.mean():+.4f}/{np.sqrt(np.mean(delta**2)):.4f}"


def faces(source, texture):
    # Each independent tile contributes one 16×16 patch, 256 full-res
    # locations, and all their fully contained box footprints.
    rng = np.random.default_rng(12851)
    tiles = rng.choice(64*64, size=96, replace=False)
    y, x = np.mgrid[:16, :16]
    u = (tiles[:, None] % 64*16 + x.ravel()).ravel()
    v = (tiles[:, None] // 64*16 + y.ravel()).ravel()
    z = source[:, :, 0]
    rho = source[v, u, 1] / source[:, :, 1].mean()
    sky, rays = transport(z, u, v)
    print("mip count  sky              cosine           cosine*sky       cone             fitted")
    for mip in range(5):
        n = 1 << mip

        def average(a):
            return a.reshape(-1, 16//n, n, 16//n, n).mean(axis=(2, 4)).ravel()

        def origin(indices):
            return indices.reshape(-1, 16, 16)[:, ::n, ::n].ravel()//n

        a = texture[mip][1, origin(v), origin(u)]
        ux, uy = (a[:, :2].T*255-128)/127
        uz = np.sqrt(np.clip(1-ux*ux-uy*uy, 0., 1.))
        tint, access = a[:, 2]*255/128, a[:, 3]
        target, baseline, static, dot = [], [], [], []
        for lx, ly, up, cosine, beam in rays:
            target.append(average(beam*rho))
            baseline.append(average(cosine*rho))
            static.append(average(cosine*rho*sky))
            dot.append(np.maximum(0., ux*lx + uy*ly + uz*up))
        target = np.asarray(target)

        def cone(aperture):
            cut = (1-access)*aperture
            return np.maximum(np.asarray(dot)-cut, 0.)*tint*access/(1-cut)**2

        print(f"{mip:3} {len(a):5}", error(access*tint, average(rho*sky)),
              error(baseline, target), error(static, target), error(cone(1.), target),
              error(cone(1-.2*mip), target))


def talus(source, texture):
    # Fit the near-field estimate on one half of the tile. Test against
    # the geometry of the other half. The legacy texture already carries
    # relative occlusion in the pigment channel.
    rng = np.random.default_rng(58674)
    u, v = rng.integers(0, 1024, (2, 16384))
    sky, _ = transport(source[:, :, 0], u, v)
    a = texture[0][0, v, u]
    height = a[:, 3]-.5
    gradient = ((2*a[:, :2]-1)**2).sum(axis=1)
    features = np.stack([np.ones_like(height), height, gradient], axis=1)
    train = u < 512
    fit = np.linalg.lstsq(features[train], sky[train], rcond=None)[0]
    predicted = np.clip(features[~train] @ [.88, .53, -.36], 0., 1.)
    print("Talus fit", fit.round(4), "mean", error(sky[train].mean(), sky[~train]),
          "in shader", error(predicted, sky[~train]))


if __name__ == "__main__":
    fields = np.memmap(Path(sys.argv[1]), np.float32, "r", shape=(2, 1024, 1024, 2))
    texture = list(levels(sys.argv[2] if len(sys.argv) > 2 else "assets/talus.mat.zst"))
    faces(fields[0], texture)
    talus(fields[1], texture)
