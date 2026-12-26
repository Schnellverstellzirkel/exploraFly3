#!/usr/bin/env python3
"""Continue survey banks below a hydro-flattened water surface.

Input and output are native 4096² uint16 terrain posts, encoded in sixteenths
of a metre with zero at code 2048. Only submerged posts are eligible. No
colour, camera, projection, or shoreline polygons enter the calculation.
"""

from pathlib import Path
import argparse

import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree

SIDE = 4096
ZERO = 2048


def plateau_support(codes, level):
    """Distinguish contiguous level survey footprints from isolated matches."""
    flat = codes == level
    labels, _ = nd.label(flat, structure=nd.generate_binary_structure(2, 2))
    significant = np.bincount(labels.ravel()) >= 256
    significant[0] = False
    core = significant[labels]
    # The raw bank can pass just below zero before reaching level water.
    # Include the 3-post band occupied by the contour reconstruction filter.
    shallow = (codes >= level) & (codes <= ZERO)
    return nd.binary_dilation(core, iterations=3, mask=shallow)


def values(grid, points):
    """Coordinates are continuous post indices, in east/north order."""
    return nd.map_coordinates(grid, points[:, ::-1].T, order=1, mode="nearest")


def contacts(dry):
    """Locate a crossing on each edge that changes sign, preserving topology."""
    occupancy = nd.gaussian_filter(dry.astype(np.float32), 1.0, truncate=3.0)
    points = []
    for axis in (0, 1):
        y, x = np.nonzero(np.diff(dry, axis=axis))
        p = np.column_stack((x, y))
        step = np.eye(2)[1 - axis]
        f = values(occupancy, p)
        g = values(occupancy, p + step)
        # One quantization interval inside the original edge. A thin islet
        # can disappear from the low-pass contour, so retain every sign flip.
        with np.errstate(divide="ignore", invalid="ignore"):
            t = np.where((g - f) * (0.5 - f) > 0, (0.5 - f) / (g - f), 0.0)
        t = np.where(g == f, 0.5, t)
        points.append(p + np.clip(t, 1 / 16, 15 / 16)[:, None] * step)
    q = np.concatenate(points)
    grad = np.column_stack([values(np.gradient(occupancy, axis=k), q)
                            for k in (1, 0)])
    return q, grad / np.maximum(1e-8, np.linalg.norm(grad, axis=1))[:, None]


def slopes(height, q, normal):
    """Robust local rise per native post on the exposed side of the bank."""
    samples = np.stack([values(height, q + r * normal) / r for r in (1, 2, 4)], axis=1)
    # A transect across a peninsula may reach another water body. Retain
    # positive observations only. A single dry-post quantum bounds the prior.
    valid = samples > 0
    count = valid.sum(axis=1)
    ordered = np.sort(np.where(valid, samples, np.inf), axis=1)
    return np.select(
        [count == 3, count == 2, count == 1],
        [ordered[:, 1], 0.5 * (ordered[:, 0] + ordered[:, 1]), ordered[:, 0]],
        default=1 / 16,
    )


def deepen(codes, shelf):
    rows, cols = codes.shape
    if min(rows, cols) < 2:
        raise ValueError("A survey grid must contain at least one cell")
    code = int(np.rint(ZERO + 16 * shelf))
    if not 0 < code < ZERO:
        raise ValueError("Expected the below-zero level of a flattened survey surface")
    support = plateau_support(codes, code)
    if not support.any():
        return codes.copy()
    q, normal = contacts(codes > ZERO)
    if len(q) < 6:
        return codes.copy()
    bank = slopes((codes.astype(np.float32) - ZERO) / 16.0, q, normal)
    tree = cKDTree(q)
    result = codes.copy()
    indices = np.flatnonzero(support)
    for begin in range(0, len(indices), 65536):
        ids = indices[begin:begin + 65536]
        wet = np.column_stack((ids % cols, ids // cols))
        gap, near = tree.query(wet, k=6)
        gap2 = gap * gap
        # Resolve the component of the displacement normal to the shore.
        # Distances to isolated contour samples would create a scalloped edge.
        projected = ((q[near] - wet[:, None, :]) * normal[near]).sum(axis=2)
        weight = 1.0 / (0.04 + gap2) ** 2
        d = (weight * np.maximum(0, projected)).sum(axis=1) / weight.sum(axis=1)
        d = np.clip(d, 0.2 * gap[:, 0], gap[:, 0])
        weight = 1.0 / (0.4 + gap2) ** 2
        rise = (weight * bank[near]).sum(axis=1) / weight.sum(axis=1)
        depth = d * rise
        # The coarsest relevant contact spacing is a few hundred metres.
        # Beyond that interval the unknown bed returns to the input shelf.
        fade = np.clip((gap[:, 0] - 16) / 16, 0.0, 1.0)
        fade *= fade * (3 - 2 * fade)
        prior = (ZERO - codes.flat[ids].astype(float)) / 16
        depth += (prior - depth) * fade
        result.flat[ids] = ZERO - np.clip(np.rint(16 * depth), 1, 112 * 16)
    if np.any((result != codes) & (codes > ZERO)) or np.any((result > ZERO) != (codes > ZERO)):
        raise ValueError("A dry post or a water label changed")
    if np.any(result[[0, -1]] != codes[[0, -1]]) or np.any(result[:, [0, -1]] != codes[:, [0, -1]]):
        raise ValueError("Atlas seam changed")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("conditioned", type=Path)
    parser.add_argument("--shelf", type=float, required=True,
                        help="Flat water level after applying the game datum, metres")
    args = parser.parse_args()
    if args.raw.resolve() == args.conditioned.resolve():
        parser.error("Use a separate output file")
    raw = np.fromfile(args.raw, dtype="<u2").reshape(SIDE, SIDE)
    updated = deepen(raw, args.shelf)
    changed = updated != raw
    print(args.raw.name, int(changed.sum()), "submerged changes, 0 dry changes, 0 label changes")
    updated.astype("<u2", copy=False).tofile(args.conditioned)


if __name__ == "__main__":
    main()
