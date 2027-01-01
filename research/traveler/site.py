"""Recover oriented blocks of roofs and thin barriers from survey measurements."""

import argparse
import struct
import subprocess
from pathlib import Path

import corridor
import numpy as np
import plantings
from returns import SOUTH, WEST
from scipy import ndimage as nd
from scipy.spatial import ConvexHull, cKDTree
from stand import envelope, evaluate, write_crowns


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


def fitted_sections(roofs):
    """Resolve the two workshop levels and add the later fabrication hall."""
    # Separate 3DEP height modes and fit the double pitches in the two
    # populations independently. The lower roof wraps three sides. A
    # nested pair avoids seams through its eaves at the outer corners.
    # Omitting one in seven pulses for validation shifts the centre by
    # 0.64 m. Allow one raster cell and check the footprint as well.
    offset = np.linalg.norm(roofs[:, :2] - [243.65, 197.41], axis=1)
    size = abs(roofs[:, 2:4] - [25.0, 17.0])
    i = np.flatnonzero((offset < 1.0) & (size.max(axis=1) < 2.0))
    if len(i) != 1:
        raise ValueError("Check stepped workshop against the current scan")
    sections = np.array(
        [
            # End the lower section behind the exposed gable so its
            # 16 cm eave returns against the wall beside the tall bay.
            [243.66, 197.60, 27.64, 25.05, 0.235, 5.67, 0.55, 0.73, 0],
            [246.10, 198.18, 23.54, 19.19, 0.235, 7.19, 0.42, 0.73, 1],
            # Present in both 2022 and 2024 NAIP, absent in 2018 3DEP.
            [364.72, 836.75, 24.50, 18.40, -0.852, 4.05, 0.40, 0.92, 0],
        ],
        dtype="<f4",
    )
    updated = roofs.copy()
    updated[i] = sections[0]
    return np.vstack([updated, sections[1:]]), sections


def foliage_evidence(crowns, spectra, single, multiple):
    # Evaluate a neighbourhood in the original survey. Both canopy and
    # eaves can generate multiple echoes, but a continuous canopy also
    # exhibits high relative near-infrared reflectance. Do not equate
    # missing imagery with pavement.
    y, x = crowns[:, :2].astype(int).T

    def area(values):
        return nd.uniform_filter(values, 7, output=np.float32)[y, x]

    r = spectra[:, :, 0].astype(np.float32)
    ir = spectra[:, :, 3].astype(np.float32)
    ndvi = (ir - r) / (1 + ir + r)
    mineral = area((ir > 0) & (ndvi < 0.055))
    leaf = area((ir > 0) & (ndvi > 0.12))
    penetrated = area(multiple)
    porous = penetrated / np.maximum(0.05, area(single) + penetrated)
    return mineral, leaf, porous


def reconcile(crowns, roofs, evidence=None):
    # The same measured points may support both a shiny roof and a false
    # secondary crown. Test the final oriented footprint, including eaves,
    # against the quantized centre and the full mesh support radius.
    xy = np.rint(crowns[:, [1, 0]] * 16) / 16 + [WEST, SOUTH]
    tree = cKDTree(xy)
    clearance = np.full(len(crowns), np.inf)
    if evidence is None:
        # A second pass over additional measured sections enforces
        # geometry alone. The spectral decisions have already been made.
        mineral = leaf = porous = np.zeros(len(crowns))
    else:
        mineral, leaf, porous = evidence
    solid = (mineral > 0.45) & (leaf < 0.22) & (porous < 0.48)
    returns = np.zeros(len(crowns), bool)
    entry = np.zeros(len(crowns), bool)
    for x, y, a, b, heading, eave, rise, _, door in roofs:
        c, s = np.cos(heading), np.sin(heading)
        idx = tree.query_ball_point([x, y], np.hypot(a, b) * 0.5 + 32.0)
        local = (xy[idx] - [x, y]) @ np.array([[c, -s], [s, c]])
        extent = np.abs(local) - [0.5 * a, 0.5 * b]
        distance = np.linalg.norm(np.maximum(0, extent), axis=1)
        clearance[idx] = np.minimum(clearance[idx], distance)
        # Prefer an opaque eave when the elevation, height and multispectral
        # footprint all support one. Allow a real crown to extend over a wall.
        height = crowns[idx, 2]
        same = (height >= eave - 1.6) & (height <= eave + rise + 0.85)
        returns[idx] |= (distance < 5.0) & solid[idx] & same
        # Preserve the loading apron of a fitted door. A loading area
        # needs access even when the older scan supports a narrow plant.
        industrial = b > 14 or a > 26 or eave > 5.6
        k = int(door)
        across, normal = (k % 2, 1 - k % 2)
        w, depth = (a, b) if across == 0 else (b, a)
        sign = 1 if k in (1, 2) else -1
        radius = 0.415 * w if industrial else 0.6
        approach = min(depth * 0.55, 9.0) if industrial else 2.2
        side = np.abs(local[:, across]) - radius
        front = local[:, normal] * sign - 0.5 * depth
        entry[idx] |= (side < 0.30) & (front > 0) & (front < approach)
    limited = np.minimum(crowns[:, 3], (clearance - 0.55) / 1.5)
    keep = limited >= np.maximum(0.5, crowns[:, 3] * 0.35)
    print(
        f"{np.count_nonzero(keep & returns)} roof echoes, "
        f"{np.count_nonzero(keep & ~returns & entry)} additional entrance conflicts"
    )
    # A short opaque object on a continuously mineralized plot beside
    # a building is more likely parked equipment than an isolated crown.
    # Require both sources to agree. Preserve shrubs beyond these plots.
    yard = (
        (clearance < 22.0)
        & (mineral > 0.88)
        & (leaf < 0.04)
        & (porous < 0.48)
        & (crowns[:, 2] < 4.2)
    )
    print(f"{np.count_nonzero(keep & ~returns & ~entry & yard)} low objects on mineral yards")
    keep &= ~(returns | entry | yard)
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


def clear_equipment(crowns):
    """Keep broad or unrelated crowns around the surveyed small structures."""
    # X, Y, measured height above local ground and plan support in metres.
    # These are laser envelopes. A barely sampled mast may only return
    # its cabinet or cross arm. Require agreement in plan and elevation.
    equipment = [
        (62.30, -111.45, 3.13, 3.55),
        (66.58, -124.78, 4.04, 1.16),
        (-213.24, 435.74, 6.61, 2.98),
        # Five spar returns with short transverse arms on the yard side.
        (184.15, 793.70, 9.72, 1.20),
        (203.86, 799.70, 10.46, 1.20),
        (213.35, 824.30, 9.91, 1.20),
        (182.02, 846.10, 9.45, 1.20),
        (264.30, 870.45, 10.20, 1.20),
        # Short, planar transverse arms along the retail road.
        (198.65, 252.93, 8.45, 1.20),
        (221.12, 258.04, 8.39, 1.20),
        (204.10, 410.24, 8.21, 1.20),
        (196.80, 548.83, 7.93, 1.20),
        # Uniform circular roofs. Ridge steps distinguish two shell
        # heights despite several crown candidates on the same roof.
        (312.01, 820.50, 7.41, 2.94),
        (316.71, 824.26, 7.40, 2.94),
        (330.68, 794.19, 4.95, 2.94),
        (335.28, 798.18, 4.89, 2.94),
        (339.74, 802.16, 5.07, 2.94),
        (318.70, 836.89, 4.96, 2.94),
        (323.32, 840.21, 4.96, 2.94),
    ]
    x, y = np.rint(crowns[:, [1, 0]].T * 16) / 16
    height, radius = np.rint(crowns[:, 2:].T * 256) / 256
    keep = np.ones(len(x), bool)
    for east, north, top, reach in equipment:
        inside = (x + WEST - east) ** 2 + (y + SOUTH - north) ** 2 <= reach**2
        same = (abs(height - top) <= 0.9) & (radius <= reach + 0.85)
        keep &= ~(inside & same)
    print(f"{(~keep).sum()} equipment echoes")
    return crowns[keep]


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
    original = np.array(records, dtype="<f4").reshape(-1, 9)
    roofs, extra = fitted_sections(original)
    fences = (load("line") + np.array([WEST, SOUTH, WEST, SOUTH, 0])).astype("<f4")
    if not np.all(np.isfinite(roofs)) or not np.all(np.isfinite(fences)):
        raise ValueError("Nonfinite site survey")
    np.save(args.cache / "footprints", roofs)
    candidates = load("crowns")
    evidence = foliage_evidence(candidates, load("spectra"), load("single"), load("multiple"))
    caps = reconcile(candidates, original, evidence)
    caps, retail = plantings.revisit(
        caps, *(load(k)[plantings.WINDOW] for k in ("spectra", "top", "ground", "multiple"))
    )
    if len(retail):
        caps = np.vstack([caps, reconcile(retail, roofs)])
    caps = corridor.road_clearance(caps, roofs, corridor.read(args.cache))
    caps = clear_equipment(caps)
    caps = reconcile(caps, extra)
    if args.check:
        scale = np.array([16, 16, 256, 256])
        print(f"{len(roofs)} roof sections, {len(fences)} barriers")
        evaluate(np.rint(caps * scale) / scale, load("validation") - load("ground"), load("roof"))
        return
    # Reconstruct the sky obstruction from exactly the accepted crowns,
    # including the effects of quantization and roadside clearance.
    quantum = np.array([16, 16, 256, 256])
    np.save(
        args.cache / "occluders", envelope(np.rint(caps * quantum) / quantum, load("roof").shape)
    )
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
