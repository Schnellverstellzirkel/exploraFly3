"""Fit and embed road grades into a survey, sharing all edges with the terrain."""

import struct
import subprocess

import numpy as np
from returns import SOUTH, WEST
from scipy import ndimage as nd
from scipy import sparse
from scipy.sparse.linalg import spsolve
from scipy.spatial import cKDTree


def read(cache):
    with np.load(cache / "routes.npz") as file:
        return [v.astype("<f4").astype(float) for v in file.values()]


def geometry(paths):
    a = np.vstack([q[:-1] for q in paths])
    b = np.vstack([q[1:] for q in paths])
    delta = b[:, :2] - a[:, :2]
    length = np.linalg.norm(delta, axis=1)
    if (
        np.min(length) < 0.1
        or np.max(length) > 12
        or np.max(abs(a[:, 2] - b[:, 2]) / length) > 0.49
    ):
        raise ValueError("Degenerate road interval")
    return a, b, delta, length


def closest(points, paths, limit):
    # Include every segment capable of reaching the aperture. A fixed
    # number of neighbours can lose the wider road at a junction.
    a, b, v, length = geometry(paths)
    c = (a[:, :2] + b[:, :2]) * 0.5
    radii = np.maximum(a[:, 2], b[:, 2]) + length * 0.5 + limit
    found = cKDTree(points).query_ball_point(c, radii)
    i = np.repeat(np.arange(len(a)), list(map(len, found)))
    k = np.concatenate(found).astype(int)
    rel = points[k] - a[i, :2]
    t = np.clip((v[i] * rel).sum(axis=1) / length[i] ** 2, 0.0, 1.0)
    distance = np.linalg.norm(rel - t[:, None] * v[i], axis=1) - (a[i, 2] + t * (b[i, 2] - a[i, 2]))
    out = np.full(len(points), limit)
    np.minimum.at(out, k, distance)
    return out


def road_clearance(caps, roofs, paths):
    xy = np.rint(caps[:, [1, 0]] * 16) / 16 + [WEST, SOUTH]
    distance = closest(xy, paths, 20.0)
    # Tall crowns may overhang the shoulder. Keep trunks out and enforce
    # lateral crown clearance below vehicle height.
    low = caps[:, 2] < 8.0
    bound = np.maximum(0.55, caps[:, 3] * 1.5)
    limit = np.where(low, np.minimum(caps[:, 3], (distance - 0.3) / 1.5), caps[:, 3])
    keep = (distance > np.maximum(0.5, bound * 0.135)) & (
        limit >= np.maximum(0.5, 0.4 * caps[:, 3])
    )
    out = caps[keep].copy()
    out[:, 3] = limit[keep]
    print(
        f"Roads exclude {(~keep).sum()} crowns. {len(out)} remain, nearest stem {distance[keep].min():.2f} m from edge."
    )
    edges = []
    for x, y, a, b, angle, *_ in roofs:
        p = np.array([[a, b], [a, -b], [-a, -b], [-a, b]]) * 0.5
        u = np.concatenate(
            [
                np.linspace(r, s, 2 + int(np.linalg.norm(r - s) * 4))
                for r, s in zip(p, np.roll(p, 1, axis=0))
            ]
        )
        c, s = np.cos(angle), np.sin(angle)
        edges.append(u @ np.array([[c, s], [-s, c]]) + [x, y])
    clearance = closest(np.vstack(edges), paths, 5.0)
    print(f"Nearest building wall {clearance.min():.2f} m from a road")
    if np.min(clearance) < 0.45:
        raise ValueError("Building intersects a carriageway")
    return out


def spans(paths, deck):
    """Fit a distinct elevated sheet to each supported bridge-deck cluster."""
    a, b, v, ds = geometry(paths)
    roots = cKDTree(0.5 * (a[:, :2] + b[:, :2]))
    mask = np.zeros((4096, 4096), bool)
    ix, iy = (deck[:, :2] - [WEST, SOUTH]).astype(int).T
    mask[iy, ix] = True
    labels, n = nd.label(nd.maximum_filter(mask, 7))
    owner = labels[iy, ix]
    output = []
    for i in range(1, n + 1):
        p = deck[owner == i].astype(float)
        if len(p) < 36:
            continue
        middle = np.median(p[:, :2], axis=0)
        gap, j = roots.query(middle)
        if gap > a[j, 2] + 2.0:
            continue
        axis = v[j] / ds[j]
        side = axis[::-1] * [1, -1]
        rotation = np.column_stack([axis, side])
        q = (p[:, :2] - middle) @ rotation
        low, high = np.percentile(q, [0.25, 99.75], axis=0)
        center = middle + rotation @ ((low + high) * 0.5)
        half = (high - low) * 0.5
        fit = np.column_stack([(p[:, :2] - center) @ rotation, np.ones(len(p))])
        valid = np.ones(len(p), bool)
        for _ in range(3):
            slope, drain, z = np.linalg.lstsq(fit[valid], p[valid, 2], rcond=None)[0]
            valid = np.abs(fit @ [slope, drain, z] - p[:, 2]) < 0.16
        if valid.mean() < 0.7 or max(abs(slope), abs(drain)) > 0.18:
            continue
        result = [*center, *axis, half[0] + 1.6, max(half[1], a[j, 2]) + 0.6, z, slope, drain]
        output.append(result)
        print(
            f"Elevated span {len(p)} samples, {result[4] * 2:.1f} x {result[5] * 2:.1f} m, z={z:.2f} m"
        )
    return np.array(output, dtype="<f4").reshape(-1, 9)


def section(p, span):
    x, y, a, b, length, width, z, grade, cross = span
    delta = p - [x, y]
    u = delta @ [a, b]
    v = delta @ [b, -a]
    return np.abs(u) - length, np.abs(v) - width, z + grade * u + cross * v


def ride(p, z, decks):
    for span in decks:
        a, b, h = section(p, span)
        z = np.where((a <= 0) & (b <= 0), h, z)
    return z


def profile(q, height, decks):
    xy = q[:, :2]
    t = np.gradient(xy, axis=0)
    normal = t[:, ::-1] * [1, -1] / np.linalg.norm(t, axis=1, keepdims=True)
    survey = xy[:, None] + normal[:, None] * (
        np.linspace(-0.75, 0.75, 9)[None, :, None] * q[:, None, 2:3]
    )
    z = height(survey)
    raw = ride(xy, np.median(z, axis=1), decks)
    n = len(xy)
    ds = np.linalg.norm(np.diff(xy, axis=0), axis=1)
    gradient = sparse.diags([-1.0 / ds, 1.0 / ds], [0, 1], shape=(n - 1, n))
    bend = sparse.diags([-1.0, 1.0], [0, 1], shape=(n - 2, n - 1)) @ gradient
    bend = sparse.diags(2.0 / (ds[1:] + ds[:-1])) @ bend
    smooth = 13.0 if q[0, 3] == 1200 else 8.0
    stiffness = (bend.T @ bend) * (smooth**4)
    line = raw
    for _ in range(3):
        weight = 1.0 / np.hypot(1.0, (line - raw) / 0.18)
        line = spsolve((stiffness + sparse.diags(weight, 0)).tocsc(), weight * raw)
    return line


def neighbourhood(paths, step, origin, n, margin):
    a, b, delta, length = geometry(paths)
    axes = delta / length[:, None]
    radius = int(np.ceil((max(a[:, 2].max(), b[:, 2].max()) + 0.5 * length.max() + margin) / step))
    y, x = np.mgrid[-radius : radius + 1, -radius : radius + 1]
    offsets = np.column_stack([x.ravel(), y.ravel()])
    for begin in range(0, len(a), 128):
        ii = np.arange(begin, min(begin + 128, len(a)))
        anchor = np.rint(((a[ii, :2] + b[ii, :2]) * 0.5 - origin) / step).astype(int)
        pixels = anchor[:, None, :] + offsets
        d = pixels * step + origin - a[ii, None, :2]
        axis = axes[ii, None, :]
        s = (d * axis).sum(axis=2)
        u = s - np.clip(s, 0.0, length[ii, None])
        v = d[:, :, 0] * axis[:, :, 1] - d[:, :, 1] * axis[:, :, 0]
        width = a[ii, None, 2] + (b[ii, None, 2] - a[ii, None, 2]) * np.clip(
            s / length[ii, None], 0.0, 1.0
        )
        gap = np.hypot(u, v) - width
        good = (gap < margin) & (np.abs(u) < margin) & np.all((pixels >= 0) & (pixels < n), axis=2)
        j = ii[np.where(good)[0]]
        x, y = pixels[good].T
        yield y * n + x, j, gap[good], u[good], v[good], s[good] / length[j]


def grade(surface, paths, x0, y0, step, decks):
    origin = np.array([x0, y0])

    def at(xy):
        return nd.map_coordinates(
            surface, ((xy - origin) / step)[..., ::-1].transpose(2, 0, 1), order=1, mode="nearest"
        )

    lines = [profile(q, at, decks) for q in paths]
    a = np.concatenate([q[:-1] for q in lines])
    b = np.concatenate([q[1:] for q in lines])
    total = np.zeros(surface.size)
    weight = np.zeros_like(total)
    blend = np.zeros_like(total)
    for k, j, gap, end, lateral, t in neighbourhood(paths, step, origin, len(surface), 8.0):
        w = np.clip((8.0 - np.maximum(gap, np.abs(end))) / 6.0, 0.0, 1.0)
        mix = w * w * (3.0 - 2.0 * w)
        # Across the road use one horizontal grade with slight drainage.
        # Overlap adjacent longitudinal estimates and share the weight
        # of intersecting corridors in a single least-squares elevation.
        w = mix**2 * np.exp(-0.5 * (end / 1.35) ** 2)
        z = a[j] + (b[j] - a[j]) * t - 0.009 * np.abs(lateral)
        np.add.at(total, k, z * w)
        np.add.at(weight, k, w)
        np.maximum.at(blend, k, mix)
    target = total / np.maximum(weight, 1.0e-12)
    result = (1.0 - blend) * surface.ravel() + blend * target
    result = result.reshape(surface.shape)

    # Keep terrain beneath suspended spans. Grade the approaches at the
    # abutments and let the measured deck cross the resulting opening.
    for span in decks:
        mid = np.rint((span[:2] - origin) / step).astype(int)
        r = int(np.ceil((span[4] + span[5] + 12) / step))
        lo = np.maximum(0, mid - r)
        hi = np.minimum(len(surface), mid + r + 1)
        yy, xx = np.mgrid[lo[1] : hi[1], lo[0] : hi[0]]
        xy = origin + step * np.stack([xx, yy], axis=2)
        u, v, h = section(xy, span)

        def fade(d):
            t = np.clip(d, 0.0, 1.0)
            return t * t * (3.0 - 2.0 * t)

        keep = fade((8.0 - v) / 4.0) * fade((0.5 - u) / 3.7)
        # A contact segment must lie on the approach plane even between
        # grid points. Constrain every possible corner of an intersected
        # cell. A millimetric setback keeps the deck visible at the seam.
        gap = np.hypot(u, np.maximum(0.0, v))
        end = fade((step * np.sqrt(2.0) + 2.25 - gap) / 2.25)
        base = result[yy, xx]
        bed = base + (surface[yy, xx] - base) * keep
        result[yy, xx] = bed + (h - 0.003 - bed) * end

    def curvature():
        values = []
        for q in paths:
            ds = np.linalg.norm(np.diff(q[:, :2], axis=0), axis=1)
            h = ride(q[:, :2], at(q[:, None, :2])[:, 0], decks)
            slope = np.diff(h) / ds
            values.extend(np.abs(np.diff(slope)) * 2.0 / (ds[1:] + ds[:-1]))
        return np.round(np.percentile(values, [50, 90, 99, 100]), 5)

    print("Station curvature p50/90/99/max (1/m)", curvature())
    surface = result
    print("Graded curvature p50/90/99/max (1/m)", curvature())
    return result


def pack(paths, decks, dest):
    raw = bytearray(struct.pack("<8sII", b"EFROAD01", len(paths), len(decks)))
    raw.extend(decks.astype("<f4").tobytes())
    for q in paths:
        raw.extend(struct.pack("<II", len(q), int(q[0, 3])))
        raw.extend(q[:, :3].astype("<f4").tobytes())
    subprocess.run(
        ["zstd", "-q", "-16", "-f", f"--stream-size={len(raw)}", "-o", str(dest)],
        input=bytes(raw),
        check=True,
    )
