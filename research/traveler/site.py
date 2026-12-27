"""Recover oriented blocks of roofs and thin barriers from survey measurements."""

import argparse
import struct
import subprocess
from pathlib import Path

import corridor
import numpy as np
from returns import SOUTH, WEST
from scipy import ndimage as nd
from scipy.spatial import ConvexHull, cKDTree
from stand import evaluate, write_crowns


def axes(xy):
    boundary = xy[ConvexHull(xy).vertices]
    delta = np.roll(boundary, 1, axis=0) - boundary
    candidates = np.unique(np.arctan2(delta[:, 1], delta[:, 0]) % (np.pi / 2))
    directions = np.column_stack([np.cos(candidates), np.sin(candidates)])
    # Ignore tiny appendages. Resolve a global orientation once for all
    # wings of an L-shaped or stepped building.
    u = xy @ directions.T
    v = xy @ np.column_stack([-directions[:, 1], directions[:, 0]]).T

    def extent(q):
        return np.diff(np.percentile(q, [0.6, 99.4], axis=0), axis=0)[0] + 1.0

    axis = directions[np.argmin(extent(u) * extent(v))]
    return np.array([axis, [-axis[1], axis[0]]])


def boxes(uv, idx, depth=0):
    q = uv[idx]
    lo, hi = np.percentile(q, [0.5, 99.5], axis=0)
    span = hi - lo + 1
    if len(idx) < 28 or min(span) < 3.3:
        return
    area = np.prod(span)
    # Split only when the reduction in unsupported volume pays for an
    # extra seam. Children keep their parent's coordinate convention.
    if depth < 3 and area > 1.31 * len(idx) and len(idx) > 83:
        best = 0.84 * area
        cut = None
        for axis in (0, 1):
            order = np.argsort(q[:, axis])
            p = q[order]
            side = p[:, 1 - axis]
            w = p[:, axis]
            left = np.maximum.accumulate(side) - np.minimum.accumulate(side) + 1.0
            right = (np.maximum.accumulate(side[::-1]) - np.minimum.accumulate(side[::-1]) + 1.0)[
                ::-1
            ]
            score = (w[:-1] - w[0] + 1.0) * left[:-1] + (w[-1] - w[1:] + 1.0) * right[1:]
            ready = (w[:-1] - w[0] > 3) & (w[-1] - w[1:] > 3) & (left[:-1] > 3) & (right[1:] > 3)
            score[~ready] = np.inf
            score[:31] = np.inf
            score[-31:] = np.inf
            j = np.argmin(score)
            if score[j] < best:
                best = score[j]
                cut = idx[order[: j + 1]], idx[order[j + 1 :]]
        if cut is not None:
            for group in cut:
                yield from boxes(uv, group, depth + 1)
            return
    if area < 1.6 * len(idx):
        yield (lo + hi) * 0.5, span, idx


def buildings(roof, first, ground, spectra):
    labels, _ = nd.label(roof)
    counts = np.bincount(labels.ravel())
    for i, roi in enumerate(nd.find_objects(labels), 1):
        if counts[i] < 30:
            continue
        row, col = np.where((labels[roi] == i) & np.isfinite(first[roi]) & np.isfinite(ground[roi]))
        if len(row) < 28:
            continue
        row += roi[0].start
        col += roi[1].start
        points = np.column_stack([col + 0.5 + WEST, row + 0.5 + SOUTH])
        if np.linalg.matrix_rank(points - points.mean(axis=0)) < 2:
            continue
        frame = axes(points)
        uv = points @ frame.T
        for centre, span, k in boxes(uv, np.arange(len(points))):
            a, b = np.argsort(-span)
            x, y = centre @ frame
            size = span[a], span[b]
            heading = np.arctan2(frame[a, 1], frame[a, 0])
            r, c = row[k], col[k]
            samples = spectra[r, c, :].astype(float)
            available = samples[:, 3] > 0
            grey = 155.0
            if available.mean() > 0.4:
                red, green, blue, ir = np.median(samples[available], axis=0)
                if (ir - red) / max(1.0, ir + red) > 0.08:
                    continue
                grey = 0.25 * red + 0.65 * green + 0.10 * blue
            # Fit a two-plane ridge above a horizontal eave. Offsets in z
            # come from the local ground, so the model can follow a new DEM.
            z = first[r, c]
            near = np.median(ground[r, c])
            ridge = np.clip(1.0 - 2.0 * np.abs(uv[k, b] - centre[b]) / span[b], 0, 1)
            valid = np.abs(z - np.median(z)) < max(1.7, 0.26 * span[b])
            if valid.sum() < 20:
                continue
            trend = np.linalg.lstsq(
                np.column_stack([np.ones_like(ridge), ridge])[valid], z[valid], rcond=None
            )[0]
            slope = np.clip(trend[1], 0, 0.31 * span[b])
            eave = np.median(z - ridge * slope) - near
            if eave < 1.75 or eave > 30 or size[0] > 220:
                continue
            if slope < 0.18:
                eave += 0.5 * slope
                slope = 0.0
            # Prefer a door facing an open, unvegetated apron. Scores are
            # measured outside the actual oriented footprint on all sides.
            axis = frame[a]
            ortho = np.array([-axis[1], axis[0]])
            votes = []
            for j, normal in enumerate((-ortho, axis, ortho, -axis)):
                u = np.linspace(-0.4, 0.4, 11) * size[j % 2]
                v = size[1 - j % 2] * 0.5 + np.arange(2, 11)[:, None]
                strip = (
                    np.array([x - WEST, y - SOUTH])
                    + normal * v[..., None]
                    + u[:, None] * np.array([-normal[1], normal[0]])
                )
                ij = strip.astype(int)
                ix, iy = ij[:, :, 0], ij[:, :, 1]
                inside = (ix >= 0) & (iy >= 0) & (ix < spectra.shape[1]) & (iy < spectra.shape[0])
                ix, iy = ix[inside], iy[inside]
                rgbir = spectra[iy, ix].astype(float)
                ir = rgbir[:, 3]
                q = (ir - rgbir[:, 0]) / (1 + ir + rgbir[:, 0])
                open_ground = (first[iy, ix] - ground[iy, ix]) < 1.6
                votes.append(np.sum(open_ground * (ir > 0) * np.clip(0.11 - q, 0, 0.24)))
            yield x, y, *size, heading, eave, slope, grey / 255.0, float(np.argmax(votes))


def reconcile(crowns, roofs):
    # The same measured points may support both a shiny roof and a false
    # secondary crown. Test the final oriented footprint, including eaves,
    # against the quantized centre and the full mesh support radius.
    xy = np.rint(crowns[:, [1, 0]] * 16) / 16 + [WEST, SOUTH]
    tree = cKDTree(xy)
    clearance = np.full(len(crowns), np.inf)
    for x, y, a, b, heading, *_ in roofs:
        c, s = np.cos(heading), np.sin(heading)
        idx = tree.query_ball_point([x, y], np.hypot(a, b) * 0.5 + 32.0)
        local = (xy[idx] - [x, y]) @ np.array([[c, -s], [s, c]])
        extent = np.abs(local) - [0.5 * a, 0.5 * b]
        distance = np.linalg.norm(np.maximum(0, extent), axis=1)
        clearance[idx] = np.minimum(clearance[idx], distance)
    limited = np.minimum(crowns[:, 3], (clearance - 0.55) / 1.5)
    keep = limited >= np.maximum(0.5, crowns[:, 3] * 0.35)
    result = crowns[keep].copy()
    result[:, 3] = limited[keep]
    gap = clearance[keep] - 1.5 * np.rint(result[:, 3] * 256) / 256
    if np.min(gap) < 0.54:
        raise ValueError("Vegetation crosses a building")
    print(
        f"{len(crowns) - len(result)} excluded, {len(result)} retained, "
        f"minimum envelope clearance {np.min(gap):.3f} m"
    )
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("stand", type=Path, nargs="?")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check and (args.output or args.stand):
        parser.error("Use the complete scan to build the runtime assets.")
    if not args.check and not (args.output and args.stand):
        parser.error("Specify output paths for both the site and the stand.")

    def load(name):
        return np.load(args.cache / (name + ".npy"), mmap_mode="r")

    records = list(buildings(load("roof"), load("top"), load("ground"), load("spectra")))
    roofs = np.array(records, dtype="<f4").reshape(-1, 9)
    fences = (load("line") + np.array([WEST, SOUTH, WEST, SOUTH, 0])).astype("<f4")
    if not np.all(np.isfinite(roofs)) or not np.all(np.isfinite(fences)):
        raise ValueError("Nonfinite site survey")
    np.save(args.cache / "footprints", roofs)
    caps = reconcile(load("crowns"), roofs)
    caps = corridor.road_clearance(caps, roofs, corridor.read(args.cache))
    if args.check:
        scale = np.array([16, 16, 256, 256])
        print(f"{len(roofs)} roof sections, {len(fences)} barriers")
        evaluate(np.rint(caps * scale) / scale, load("validation") - load("ground"), load("roof"))
        return
    raw = struct.pack("<8sII", b"EFSITE02", len(roofs), len(fences))
    raw += roofs.tobytes() + fences.tobytes()
    data = subprocess.run(
        ["zstd", "-q", "-16", "-c", f"--stream-size={len(raw)}"],
        input=raw,
        stdout=subprocess.PIPE,
        check=True,
    ).stdout
    write_crowns(args.stand, caps)
    args.output.write_bytes(data)
    print(f"{len(roofs)} roof sections, {len(fences)} barriers, {len(data)} bytes")


if __name__ == "__main__":
    main()
