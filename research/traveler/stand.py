"""Estimate unlabelled crowns and roofs from the metre return cache."""

import argparse
import struct
import subprocess
from pathlib import Path

import numpy as np
from linear import barriers
from returns import SOUTH, WEST, N
from scipy import ndimage as nd
from scipy.spatial import cKDTree


def box(values, width):
    return nd.uniform_filter(values, width, output=np.float32, mode="constant")


def surfaces(top, z, single, multiple):
    h = np.where(np.isfinite(top) & np.isfinite(z), top - z, 0)
    # A single isolated high return may be a utility cable or an outlier.
    # Measure roof smoothness in elevation, independent of terrain slope.
    solid = (h > 2.1) & (h < 44)
    support = np.maximum(0.001, box(solid, 5))
    elev = np.where(solid, top, 0)
    variance = box(elev * elev, 5) / support - (box(elev, 5) / support) ** 2
    flat = (support > 0.5) & (variance < 0.58**2)
    opaque = box(multiple, 5) < 0.10 * box(single, 5) + 0.015
    core = nd.binary_opening(nd.binary_closing(solid & flat & opaque, iterations=2))
    roof = nd.binary_fill_holes(core)
    # Allow roof edges and trim to return multiple echoes. Restrict this
    # allowance to cells contiguous with a broad, single-echo roof plane.
    nearby = nd.binary_dilation(roof, iterations=2)
    crown = solid & ~nearby
    supported = box(crown, 3) > 0.27
    porous = (box(multiple, 5) > 0.10) | (variance > 0.6)
    lines, occupied = barriers(h)
    wood = crown & supported & porous & ~occupied
    # Trim spikes, preserve the outer edge, and fill occasional holes from
    # pulses that travelled through the crown to the forest floor.
    upper = np.where(wood, h, 0)
    cap = nd.rank_filter(upper, -2, size=3)
    trimmed = np.minimum(upper, cap + 0.85)
    trimmed = np.maximum(trimmed, nd.grey_closing(trimmed, size=3) * 0.9)
    return roof, trimmed, lines


def seeds(chm):
    tips = nd.gaussian_filter(chm, 0.95)
    return np.column_stack(np.where((tips == nd.maximum_filter(tips, 5)) & (chm > 2.0)))


def assignments(points, z, roots, heights):
    tree = cKDTree(roots)
    # Limit temporary storage to a few MiB. Vertical compatibility separates
    # lower neighbouring crowns from the understorey of a taller tree.
    for i in range(0, len(points), 131072):
        part = slice(i, i + 131072)
        p = points[part]
        distance, idx = tree.query(p, k=min(6, len(roots)))
        if distance.ndim == 1:
            distance, idx = distance[:, None], idx[:, None]
        h = heights[idx]
        extent = 1.85 + 0.34 * h
        cost = (distance / extent) ** 2
        dz = z[part, None] - h + 0.14 * h * cost
        cost += (dz / (1.7 + 0.28 * h)) ** 2
        selected = np.argmin(cost, axis=1)
        yield part, idx[np.arange(len(p)), selected], distance[np.arange(len(p)), selected]


def fit(chm):
    roots = seeds(chm)
    if not len(roots):
        return np.zeros((0, 4))
    points = np.column_stack(np.where(chm > 2.0))
    z = chm[tuple(points.T)]
    h = nd.maximum_filter(chm, 3)[tuple(roots.T)]
    n = len(roots)
    totals = np.zeros((6, n))
    for part, idx, distance in assignments(points, z, roots, h):
        p = points[part]
        weight = (distance <= 2.3 + 0.42 * h[idx]) * np.clip(z[part] / h[idx], 0.15, 1.0)
        w = weight**2
        offset = p - roots[idx]
        for acc, values in zip(
            totals,
            (weight > 0, weight, w, offset[:, 0] * w, offset[:, 1] * w, distance**2 * weight),
        ):
            acc += np.bincount(idx, values, n)
    count, support, mass, dy, dx, inertia = totals
    centres = roots + 0.5 + 0.66 * np.column_stack([dy, dx]) / np.maximum(mass[:, None], 0.1)
    # Combine occupied area with the second radial moment. The latter is
    # informative in partial views but needs a cap for roadside rows.
    area = np.sqrt(count / np.pi)
    span = np.sqrt(2 * inertia / np.maximum(support, 0.1))
    radius = np.clip(0.55 * area + 0.45 * span, 1.0, 1.35 + 0.44 * h)
    keep = (count >= 6) & (support >= 4) & (h >= 2.4) & (h < 40)
    return np.column_stack([centres, h, radius])[keep]


def footprints(crowns, shape):
    # Batch by radius so the scratch is proportional to the canopy area.
    for k in range(1, int(np.max(crowns[:, 3])) + 2):
        members = np.flatnonzero(np.ceil(crowns[:, 3]).astype(int) == k)
        dy, dx = np.ogrid[-k : k + 1, -k : k + 1]
        for i in range(0, len(members), 1000):
            idx = members[i : i + 1000]
            y, x = crowns[idx, :2].T[:, :, None, None]
            u, v = x.astype(int) + dx, y.astype(int) + dy
            distance2 = (u + 0.5 - x) ** 2 + (v + 0.5 - y) ** 2
            mask = (v >= 0) & (u >= 0) & (v < shape[0]) & (u < shape[1])
            flat = np.where(mask, v * shape[1] + u, -1)
            yield idx, flat, distance2


def envelope(crowns, shape):
    out = np.zeros(shape, np.float32)
    if len(crowns):
        for idx, cells, distance2 in footprints(crowns, shape):
            h, r = crowns[idx, 2:].T[:, :, None, None]
            d = distance2 / r**2
            top = h * (0.57 + 0.43 * np.sqrt(np.maximum(0, 1 - d)))
            mask = (d < 1) & (cells >= 0)
            np.maximum.at(out.ravel(), cells[mask], top[mask])
    return out


def constrain(chm, crowns):
    # Compare six radii by integrating cap error over the observed footprint.
    # A proposal on an empty cell is expensive. In occupied cells prefer a
    # slight shortfall over an overshoot since crowns combine by maximum.
    if not len(crowns):
        return crowns
    result = crowns.copy()
    search = crowns.copy()
    search[:, 3] *= 1.45
    for idx, cells, d2 in footprints(search, chm.shape):
        h, r = crowns[idx, 2:].T[:, :, None, None]
        tile = np.where(cells >= 0, chm.ravel()[cells], 0)
        best = np.full((len(idx), 1, 1), -np.inf)

        def integrate(values):
            return values.sum((1, 2), keepdims=True)

        for scale in (0.7, 0.85, 1.0, 1.15, 1.3, 1.45):
            radius = r * scale
            q = d2 / radius**2
            t = 0.57 + 0.43 * np.sqrt(np.maximum(0, 1 - q))
            evidence = np.where((q <= 1) & (tile > 0), 1.0 - q * 0.35, 0)
            observed = integrate(evidence * tile / t) / np.maximum(integrate(evidence), 1.0)
            height = np.clip(0.53 * h + 0.47 * observed, 0.86 * h, 1.04 * h)
            error = (height * t - tile) / h
            benefit = np.where(
                tile > 0, 0.39 - 1.6 * np.maximum(error - 0.06, 0) - np.abs(error) * 0.6, -0.94
            )
            score = integrate((q <= 1) * benefit) - 1.15 * r * r * (scale - 1.0) ** 2
            keep = (score > best).ravel()
            result[idx[keep], 2] = height[keep, 0, 0]
            result[idx[keep], 3] = radius[keep, 0, 0]
            best = np.maximum(best, score)
    return result


def refine(chm, initial):
    # Estimate the horizontal extent that is clear of the nearest gap.
    clearance = nd.distance_transform_edt(nd.binary_closing(chm > 2, iterations=1))
    v, u = initial[:, :2].astype(int).T
    crowns = initial.copy()
    crowns[:, 3] = np.minimum(crowns[:, 3] * 1.19, clearance[v, u] * 1.14 + 0.79)
    crowns[:, 2] *= 0.91
    crowns = constrain(chm, crowns)
    # A single maximum poorly represents connected tree groups. Cover only
    # heights still unexplained after recomputing the union of fitted caps.
    for _ in range(2):
        residual = np.maximum(0, chm - envelope(crowns, chm.shape))
        score = nd.gaussian_filter(residual, 0.95)
        v, u = np.where((score == nd.maximum_filter(score, 5)) & (chm > 2.3) & (score > 1.8))
        if not len(v):
            break
        h = chm[v, u]
        span = np.minimum(h * 0.30 + 1.0, score[v, u] / h * 1.6 + 1.6)
        lobes = np.column_stack([v + 0.5, u + 0.5, h * 0.946, span])
        crowns = np.concatenate([crowns, constrain(chm, lobes)])
    return crowns


def evaluate(crowns, reference, roof):
    # Score the upper silhouette of overlapping analytic crowns, ignoring
    # roof buffers. This is a geometric envelope test, independent of shading.
    ok = np.isfinite(reference) & (reference > 2.4) & (reference < 40)
    ok &= ~nd.binary_dilation(roof, iterations=3)
    plain = np.isfinite(reference) & (np.abs(reference) < 0.35)
    plain &= nd.maximum_filter(np.where(np.isfinite(reference), reference, 0), 5) < 1.0
    prediction = envelope(crowns, roof.shape)
    error = np.abs(reference[ok] - prediction[ok])
    print(
        f"{len(crowns)} crowns, {ok.sum()} held-out elevated cells, "
        f"coverage {np.mean(prediction[ok] > 0):.3%}, MAE {error.mean():.3f} m, "
        f"p90 {np.percentile(error, 90):.3f} m, "
        f"false cover on {plain.sum()} open cells {np.mean(prediction[plain] > 0):.3%}"
    )


def write_crowns(path, crowns):
    # Local XY at 1/16 m. Height and horizontal extent at 1/256 m.
    # Sort once for spatial locality in the renderer and in compressed form.
    y, x, height, radius = crowns.T
    order = np.lexsort((x, y, (x // 64) + (y // 64) * (N // 64)))
    records = np.column_stack([x * 16, y * 16, height * 256, radius * 256])
    if not (
        np.isfinite(records).all()
        and (records >= 0).all()
        and (records < 65536).all()
        and len(records) > 0
    ):
        raise ValueError("Unrepresentable crown")
    raw = struct.pack("<8sIiiI", b"EFSTAND1", len(crowns), WEST, SOUTH, N)
    raw += np.minimum(65535, np.rint(records[order])).astype("<u2").tobytes()
    data = subprocess.run(
        ["zstd", "-16", "-q", "-c", f"--stream-size={len(raw)}"],
        input=raw,
        stdout=subprocess.PIPE,
        check=True,
    ).stdout
    path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.check and args.output:
        parser.error("Use the complete scan to build the runtime asset.")

    def load(name):
        return np.load(args.cache / (name + ".npy"), mmap_mode="r")

    ground = load("ground")
    roof, chm, lines = surfaces(load("top"), ground, load("single"), load("multiple"))
    np.save(args.cache / "roof", roof)
    np.save(args.cache / "line", lines)
    np.save(args.cache / "chm", chm)
    initial = fit(chm)
    if args.check:
        evaluate(initial, load("validation") - ground, roof)
    crowns = refine(chm, initial)
    if args.check:
        evaluate(crowns, load("validation") - ground, roof)
    np.save(args.cache / "crowns", crowns)
    if args.output:
        write_crowns(args.output, crowns)
    print("final", len(crowns))


if __name__ == "__main__":
    main()
