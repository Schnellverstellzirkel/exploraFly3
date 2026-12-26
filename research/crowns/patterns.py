"""Stratified resampling of survey crown groups by altitude and predicted cover."""
import struct
import sys
import numpy as np
from pathlib import Path


def build(features, source):
    cells = np.fromfile(features, '<f4').reshape(-1, 7)
    h, dx, dy, _, ndvi, _, q = cells.T
    i = np.arange(len(cells))
    x, y = i % 409, i // 409
    # Match the spatial split used in tools/crown-fit.hpp.
    test = ((x // 51) * 3 + y // 51) % 5 == 2
    valid = (~test & (h >= 1) & (h < 1000) & (ndvi >= 7) & (np.hypot(dx, dy) <= 1.75)
             & (x > 0) & (y > 0) & (x < 408) & (y < 408))
    crowns = np.fromfile(source, dtype='<u2,<u2,u1,u1', offset=12)
    tx, ty, height, radius = (crowns[name] for name in crowns.dtype.names)
    ix = np.where((tx < 409 * 160) & (ty < 409 * 160))[0]
    key = tx[ix] // 160 + 409 * (ty[ix].astype(int) // 160)
    count = np.bincount(key, minlength=len(h))
    sort_order = np.argsort(key, kind='stable')
    order = ix[sort_order]
    rows = np.column_stack((tx[order] % 160, ty[order] % 160, height[order], radius[order])).astype('u1')
    start = np.r_[0, count.cumsum()]
    means = np.bincount(key, weights=height[ix], minlength=len(h)) / np.maximum(1, count)
    def aggregate(w):
        return np.bincount(key, weights=w, minlength=len(h))

    z, r = height[ix]/6, radius[ix]/32
    # Match the joint distribution with a small deterministic collection of
    # complete examples. Use both moments and cumulative histograms to keep
    # the tails of crown size, occupancy and maturity.
    bins = [7*(count == 0), count, count**2/16, aggregate(z)/10,
            aggregate(z*z)/170, aggregate(r*r)/5, aggregate(r)/2]
    bins += [4*(count >= k) for k in (3, 5, 7, 9, 11, 13)]
    bins += [aggregate(z >= k) for k in (5, 7, 9, 12, 16, 20)]
    bins += [aggregate(r >= k) for k in (1, 1.5, 2, 2.5, 3)]
    bins += [3*(means >= k*6) for k in (5, 7, 9, 11, 15, 20)]
    # Within-group variation affects the correlation of neighbouring marks.
    bins += [(aggregate(z*z)-aggregate(z)**2/np.maximum(count,1))/10,
             (aggregate(r*r)-aggregate(r)**2/np.maximum(count,1))*6]
    # Under rotations and reflections these harmonics measure visible
    # regularity at the 10 m placement pitch and its subdivisions.
    phase = (rows[:, :2]+.5) * (2*np.pi / 160)
    for k in range(1, 6):
        w = np.empty(len(order))
        w[sort_order] = np.cos(k * phase).mean(axis=1)
        bins.append(1.5*aggregate(w))
    vectors = np.column_stack(bins)

    def prototypes(choices):
        # Greedy feature-mean matching followed by one-for-one exchanges.
        src = vectors[choices]
        target = src.mean(axis=0)
        # Thinning a radius of 1.5 m at the left and lower edge removes
        # on average 4*r^3*lambda/(3*10) of proposals at density lambda.
        # Additional losses occur on steep shores, narrow roads and cells
        # touching the quantized cover cutoff.
        gain = .029 + .0045*target[1]
        target[0] *= 1-gain
        target[1:7] *= 1+gain
        target[2] *= 1+gain
        target[13:24] *= 1+gain
        target[30:32] *= .79
        target[-5:] = 0
        src = np.ascontiguousarray(src - target)
        penalty = np.einsum('ij,ij->i', src, src)*.5
        use = np.zeros(len(choices))
        err = np.zeros(src.shape[1])
        selection = []
        for j in range(128):
            if j >= 64:
                old = selection[j-64]
                err -= src[old]
                use[old] = 0
            at = np.argmin(src @ err + penalty + use)
            err += src[at]
            use[at] = np.inf
            selection.append(at)
        return choices[selection[64:]]

    strata = np.digitize(h, [300, 600, 800])
    data, offsets = [], [0]
    for a in range(4):
        for b in range(16):
            if b == 0:
                offsets.extend([offsets[-1]] * 64)
                continue
            # Fall back to the closest productive stand at this elevation
            # when the requested combination is absent or very sparsely seen.
            choices = np.flatnonzero(valid & (strata == a) & (q == b))
            if len(choices) < 64:
                pool = np.flatnonzero(valid & (strata == a) & (q > 0))
                choices = pool[np.argsort(abs(q[pool] - b), kind='stable')[:128]]
            chosen = prototypes(choices)
            for n in sorted(chosen, key=means.__getitem__):
                data.append(rows[start[n]:start[n+1]])
                offsets.append(offsets[-1]+count[n])
    assert len(offsets) == 4*16*64+1 and offsets[-1] < 65536
    payload = np.asarray(offsets, dtype='<u2').tobytes() + np.vstack(data).tobytes()
    crc = 0xffffffff
    for byte in payload:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ ((crc & 1)*0x82f63b78)
    return struct.pack('<4sII', b'EFP1', offsets[-1], crc ^ 0xffffffff) + payload


if __name__ == '__main__':
    out = build(sys.argv[1], sys.argv[2])
    Path(sys.argv[3]).write_bytes(out)
    print(f'{len(out)} bytes, {struct.unpack_from("<I", out, 4)[0]} donor records')
