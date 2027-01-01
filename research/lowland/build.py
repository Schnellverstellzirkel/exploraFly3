#!/usr/bin/env python3
"""Build the mapped meadow and gravel survey from N50, terrain and Sentinel-2."""
import hashlib
import subprocess
import sys
import struct
import numpy as np
import tifffile
from scipy import ndimage as ndi

import quarries
from fetch import root, work, early, scene, spans, bands
sys.path.insert(0, str(root / "research/plots"))
from contours import fields

N = 4096
sw = np.array([358720, 6824520])  # Olden terrain node (0,0), UTM32N


def parcels(feature=b"DyrketMark"):
    # Keep compound faces separate and honour holes. A 10 m point near
    # a boundary is treated as uncertain in the subsequent inference.
    mask = np.zeros((N, N), np.uint16)
    archive = work / 'Stryn.zip'
    if hashlib.sha256(archive.read_bytes()).hexdigest() != (
            'e53ba93d56d170b7629ea239342acbd719116072c35a0bc4a1de48d72a21b928'):
        raise ValueError('Check revised Stryn map')
    for index, (_, lines) in enumerate(fields(archive, feature), 1):
        xy = (np.asarray(lines) / 100 - sw) / 10
        x, y = xy.min((0, 1))
        u, v = xy.max((0, 1))
        if x > N or y > N or u < 0 or v < 0:
            continue
        sy, ey = xy[:, :, 1].T
        for r in range(max(int(y), 0), min(int(v) + 1, N)):
            cross = xy[(sy > r + .5) != (ey > r + .5)]
            delta = cross[:, 1] - cross[:, 0]
            t = (r + .5 - cross[:, 0, 1]) / delta[:, 1]
            xs = np.ceil(cross[:, 0, 0] + t * delta[:, 0] - .5).astype(int)
            for x1, x2 in np.sort(xs).reshape(-1, 2):
                x1, x2 = max(0, x1), min(N, x2)
                if x2 > x1:
                    mask[r, x1:x2] = index
    return mask


def spectral(x, y):
    # Gather only needed cells from eight 1024² COG tiles per band.
    col = x + (sw[0] - 300000) // 10
    row = (6900000 - sw[1]) // 10 - 1 - y
    sources = [(scene, b) for b in bands] + [(a, b) for a in early for b in ('B04', 'B08')]
    values = np.full((len(x), len(sources)), -1, np.int32)
    digest = hashlib.sha256()
    for j, (date, band) in enumerate(sources):
        for left, r, right, _ in spans:
            path = work / str(r) / f'{date}-{band}.tif'
            with tifffile.TiffFile(path) as tif, path.open('rb') as f:
                p = tif.pages[0]
                if (p.shape != (10980, 10980) or p.tilewidth != 1024 or p.tilelength != 1024 or
                        p.tags[33922].value[3:5] != (300000, 6900000) or
                        p.tags[33550].value[:2] != (10, 10) or
                        p.geotiff_tags['ProjectedCSTypeGeoKey'] != 32632):
                    raise ValueError('Expected 10 m 32VLP')
                for c in range(left, right):
                    where = (col // 1024 == c) & (row // 1024 == r)
                    tile = 11 * r + c
                    f.seek(p.dataoffsets[tile])
                    chunk = f.read(p.databytecounts[tile])
                    digest.update(chunk)
                    data = p.decode(chunk, tile)[0].reshape((1024, 1024))
                    values[where, j] = data[row[where] % 1024, col[where] % 1024]
    if digest.hexdigest() != 'a03e34cfae1867bf36aef0218d845198f88cf70e8614e066aa86c793fba27e72':
        raise ValueError('Check revised 32VLP observations')
    if values.min() < 0:
        raise ValueError('Mapped land outside observation window')
    return values * .0001


def vegetation():
    packed = subprocess.check_output(['zstd', '-qd', '-c', root / 'assets/olden.veg'])
    return np.frombuffer(packed, '<u2').reshape((N, N))


def observe(veg):
    face = parcels()
    print('Mapped centres, any snow', (face != 0).sum(), np.sum((face != 0) & ((veg & 0x0f00) > 0)))
    y, x = np.where((face != 0) & (veg != 0))
    data = spectral(x, y)
    print('Visible centres', len(x), 'over', np.unique(face[y, x]).size, 'mapped regions')
    return x, y, face[y, x], (veg[y, x] >> 12) / 15., data


def ramp(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def graph(x, y, face, series):
    # Compare contiguous observations only. Keep the N50 roads, holes
    # and separate faces as hard constraints on the region graph.
    key = y * N + x
    a = np.repeat(np.arange(len(key)), 2)
    shift = np.tile([1, N], len(key))
    b = np.minimum(len(key) - 1, np.searchsorted(key, key[a] + shift))
    keep = (key[b] == key[a] + shift) & (face[a] == face[b]) & (x[b] >= x[a])
    a, b = a[keep], b[keep]
    cost = np.linalg.norm(series[a] - series[b], axis=1)
    order = np.argsort(cost, kind='stable')
    parent = list(range(len(key)))
    size = [1] * len(key)
    limit = [.68] * len(key)

    def ancestor(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    edges = list(zip(a[order].tolist(), b[order].tolist(), cost[order].tolist()))
    for small in (False, True):
        for i, j, c in edges:
            i, j = ancestor(i), ancestor(j)
            if i == j:
                continue
            if size[i] < size[j]:
                i, j = j, i
            if small:
                if size[j] >= 34 or c > .20:
                    continue
            elif c > min(limit[i], limit[j]):
                continue
            parent[j] = i
            size[i] += size[j]
            limit[i] = c + .68 / size[i]
    group = np.unique([ancestor(i) for i in range(len(key))], return_inverse=True)[1]
    return group, a, b


def margins(group, a, b):
    # Opposite signs on long shared boundaries let a bilinear sample of
    # the distance field recover the narrow strip between observations.
    # An odd cycle can leave a weaker edge on a shorter boundary.
    edges = np.sort(np.stack([group[a], group[b]], 1), axis=1)
    links, weights = np.unique(edges[edges[:, 0] != edges[:, 1]], axis=0, return_counts=True)
    adjacency = [[] for _ in range(group.max() + 1)]
    for (i, j), n in zip(links, weights):
        adjacency[i].append((j, n))
        adjacency[j].append((i, n))
    sign = np.ones(len(adjacency))
    order = np.argsort(-np.bincount(group), kind='stable')
    for _ in range(6):
        for i in order:
            if sum(n * sign[j] for j, n in adjacency[i]) * sign[i] > 0:
                sign[i] *= -1
    print('Internal edge support', np.average(sign[links[:, 0]] != sign[links[:, 1]], weights=weights))
    # Two interior distances resolve one headland. Smooth the signed
    # estimate over adjacent observations to round the 10 m stair steps.
    hit = group[a] == group[b]
    degree = np.bincount(np.concatenate([a[hit], b[hit]]), minlength=len(group))
    distance = np.where(degree == 4, 1., 1./3.) * sign[group]
    i, j = np.concatenate([a, b]), np.concatenate([b, a])
    mass = 3 + np.bincount(i, minlength=len(group))
    for _ in range(2):
        distance = (3 * distance + np.bincount(i, distance[j], len(group))) / mass
    return distance


def reconstruct(x, y, face, cover, data):
    nir = data[:, [3, 5, 7]]
    red = data[:, [0, 4, 6]]
    ndvi = (nir - red) / np.maximum(.001, nir + red)
    signals = np.column_stack([nir * [1., .57, .57], ndvi * [.43, .22, .22]])
    group, a, b = graph(x, y, face, signals)
    size = np.bincount(group)
    print('Management units', len(size), 'quartiles m2', np.percentile(size * 100, [25, 50, 75]))
    distance = margins(group, a, b)
    # S2A spectral response fit from research/plots/photometry.hpp.
    rgb = data[:, :3] @ np.array([[ .7327059,  .4773124, -.2100183],
                                     [-.0137383,  .7703357,  .2434026],
                                     [-.1850063, -.2745825, 1.4595888]]).T
    # Reduce influence of mixed pixels, including treelines and skylit
    # breaks. Use the same weights on every band to avoid hue shifts.
    valid = (ndvi[:, 0] > .1) & (nir[:, 0] > .12)
    trust = (.03 + .97 * valid * (1 - cover) ** 2 * (.20 + .80 * np.abs(distance)))
    visible = np.clip(rgb, [.015, .020, .004], [.134, .135, .068])

    def mean(values, weights=1.):
        return np.bincount(group, weights * values) / np.bincount(group, weights * np.ones_like(x))

    def estimate(confidence):
        return np.stack([mean(c, confidence) for c in visible.T], axis=1)[group]

    err = np.linalg.norm(visible - estimate(trust), axis=1)
    weight = trust / (1 + (err / .024) ** 2)
    field = estimate(weight)
    # Share local residuals only within a management unit.
    i = np.concatenate([a, b])
    j = np.concatenate([b, a])
    w = (group[i] == group[j]) * weight[j]
    mass = weight + np.bincount(i, w, len(x))
    local = np.stack([(v * weight + np.bincount(i, v[j] * w, len(x))) /
                      np.maximum(1.e-6, mass) for v in visible.T], axis=1)
    colour = field + (local - field) * (.78 * ramp(mass, .05, 2.))[:, None]
    alpha = ((1 - ramp(cover, .11, .59)) * ramp(ndvi[:, 0], .14, .39) *
             ramp(nir[:, 0], .09, .23) * ramp(size[group], 4., 19.))
    # Model summer regrowth as a visible mixture
    # between late stubble and a green canopy from the same observation.
    # Preserve the measured brightness variation and earlier July capacity.
    summer = mean(ndvi[:, 0], weight)
    peak = mean(np.max(ndvi, axis=1), weight)
    strong = (ndvi[:, 0] > .92) & (cover < .1)
    green = np.median(visible[strong], axis=0)
    ybar = np.array([.2126, .7152, .0722])
    fresh = green / (green @ ybar)
    recovered = ramp(peak, .66, .90) * ramp(summer, .38, .69)
    gain = ramp(peak - summer, .015, .18)
    active = np.maximum(recovered * (.39 + .53 * gain), ramp(summer, .67, .92) * .69)
    spring = fresh * (colour @ ybar)[:, None]
    colour += active[group, None] * (spring - colour)
    # Large declines in greenness since either earlier date support
    # residual cut lines. No date or pass heading is ground truth.
    loss = np.maximum(ndvi[:, 1], ndvi[:, 2]) - ndvi[:, 0]
    cut = ramp(mean(loss, weight), .09, .30) * ramp(size, 30., 96.)
    # Long-axis passes in the estimated field frame. Keep the whole
    # management unit on one heading and one working width.
    dx, dy = x - mean(x)[group], y - mean(y)[group]
    theta = .5 * np.arctan2(2 * mean(dx * dy), mean(dx**2 - dy**2))
    width = .5 + .5 * np.sin(mean(x) + .36 * mean(y))
    # Keep premultiplication until after filtering, including coverage.
    diffuse = np.column_stack([colour / .2, np.ones_like(alpha)]) * alpha[:, None]
    pattern = np.column_stack([.5 + theta[group] / np.pi, width[group],
                               .5 + .5 * distance, cut[group]])
    print('Effective hectares', alpha.sum() / 100, 'mean RGB', np.average(colour, axis=0, weights=alpha))
    return diffuse, pattern


def farmyards(veg, x, y, diffuse, pattern):
    # N50 intentionally leaves holes around many buildings. In a short
    # buffer around cultivated land a low-NDVI, bright return can be a
    # hard yard or a roof. Recover its compacted substrate separately.
    seeds = np.zeros((N, N), bool)
    seeds[y, x] = True
    near = ndi.maximum_filter(seeds, size=9)
    j, i = np.where(near & (veg < 8 * 4096) & ((veg & 15) >= 5) & (((veg >> 4) & 15) < 7))
    code = veg[j, i]
    green = ((code >> 4) & 15) / 15.
    tone = (code & 15) / 15.
    canopy = (code >> 12) / 15.
    support = (1 - ramp(green, .12, .43)) * (1 - ramp(canopy, .08, .5))
    support *= ramp(tone, .26, .40)
    # Taper out at the edge of nearby agriculture.
    for width in (7, 5):
        support *= np.where(ndi.maximum_filter(seeds, size=width)[j, i], 1., .50)
    stone = (.074 + .042 * tone[:, None]) * [1., .89, .72]
    extra = np.column_stack([stone / .2, np.ones_like(green)]) * support[:, None]
    lookup = np.full((N, N), -1, np.int32)
    lookup[y, x] = np.arange(len(y))
    site = lookup[j, i]
    inside = site >= 0
    q = site[inside]
    diffuse[q] += (1 - diffuse[q, 3:]) * extra[inside]
    pattern[q, 3] *= 1 - support[inside]
    yard = np.tile([0., 0., 1., 0.], (np.count_nonzero(~inside), 1))
    print('Additional yard sites', len(yard))
    return (np.r_[x, i[~inside]], np.r_[y, j[~inside]],
            np.vstack([diffuse, extra[~inside]]), np.vstack([pattern, yard]))


def pack(x, y, albedo, pattern, veg):
    # Directory addressing is by 160 m square. Each chart has two texels
    # of padding for bilinear filtering to 20 m/pixel. Adjacent pages get
    # exactly the same data in their overlaps.
    width = 1120
    side = 16
    stride = 20
    columns = width // (2 * stride)
    pitch = N // side
    pad = (stride - side) // 2
    active = albedo[:, 3] > 0
    index = np.full((N + 2 * pad, N + 2 * pad), -1, np.int32)
    index[y + pad, x + pad] = np.arange(len(x))
    # Include pages whose native texels are empty but whose filter support
    # intersects a nearby field.
    ids = set()
    for dx in [-pad, pad]:
        for dy in [-pad, pad]:
            tx, ty = (x[active] + dx) // side, (y[active] + dy) // side
            ids.update(zip(ty.tolist(), tx.tolist()))
    ids = sorted((j, i) for j, i in ids if 0 <= i < pitch and 0 <= j < pitch)
    height = (pitch + stride * ((len(ids) + columns - 1) // columns) + 7) & ~7
    atlas = np.zeros((height, width, 4), dtype=np.float32)
    albedo = np.vstack([albedo, [0, 0, 0, 0]])
    pattern = np.vstack([pattern, [.5, .5, .5, 0]])
    for n, (ty, tx) in enumerate(ids):
        row, col = divmod(n, columns)
        if row >= 255:
            raise ValueError('Overflowing directory')
        atlas[ty, tx, :2] = [(col + 1) / 255, (row + 1) / 255]
        base = index[ty * side:ty * side + stride, tx * side:tx * side + stride]
        out = pitch + row * stride
        start = col * 2 * stride
        atlas[out:out+stride, start:start+stride] = albedo[base]
        atlas[out:out+stride, start+stride:start+2*stride] = pattern[base]
    if height != 1200:
        raise ValueError('Check survey extent against engine/plots.cpp')
    print('Survey pages', len(ids), 'extra atlas', width, height)
    pits = fields(work / 'Stryn.zip', b'Steinbrudd')
    quarries.insert(atlas, parcels(b'Steinbrudd'), veg, spectral, pits, work)
    levels = [struct.pack('<4sHH', b'EFM1', width, height)]
    for level in range(4):
        levels.append(np.rint(atlas * 255).astype('u1').tobytes())
        if level < 3:
            h, w = atlas.shape[:2]
            atlas = atlas.reshape((h // 2, 2, w // 2, 2, 4)).mean(axis=(1, 3))
    return b''.join(levels)


if __name__ == '__main__':
    vegetation_tile = vegetation()
    obs = observe(vegetation_tile)
    output = pack(*farmyards(vegetation_tile, *obs[:2], *reconstruct(*obs)), vegetation_tile)
    path = work / 'olden.plots.meadow.zst'
    subprocess.run(['zstd', '-qf', '-15', '--check', f'--stream-size={len(output)}', '-o', path], input=output, check=True)
    print(path, path.stat().st_size, hashlib.sha256(path.read_bytes()).hexdigest())
