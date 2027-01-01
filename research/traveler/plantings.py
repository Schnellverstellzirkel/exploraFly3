"""Revisit small, widely spaced trees in the surveyed retail precinct."""

import numpy as np
from returns import SOUTH, WEST
from scipy import ndimage as nd
from scipy.spatial import cKDTree


# Limits of the inspected plots in tile 905150, in local metres. Keep the
# forest estimator for contiguous crowns, including the adjoining grove.
X0, Y0 = 180, 155
WINDOW = np.s_[Y0 - SOUTH : 495 - SOUTH, X0 - WEST : 420 - WEST]


def islands(spectra, top, ground, multiple):
    """Match compact 2024 foliage islands to penetrable 2018 laser returns."""
    red, green, _, ir = np.moveaxis(spectra.astype(float), -1, 0)
    ndvi = (ir - red) / (ir + red + 1)
    # A black top hat measures shade relative to the surrounding lawn.
    # Require both high near-IR response and a visible dark core. Bright
    # irrigated grass and the deep shadows under eaves fail different tests.
    contrast = nd.grey_closing(red, 13) - red
    leaves = (red < 130) & (green >= 0.93 * red) & (green - red < 24)
    leaves &= (ir > 60) & (ndvi > 0.12) & (contrast > 25)
    labels, _ = nd.label(leaves, np.ones((3, 3)))
    h = top - ground
    # Reject the utility lines above the plantings and low returns from
    # parked vehicles. A tiny tree can have several pulses in a single cell.
    echoes = (multiple > 0) & (h > 1.3) & (h < 7)
    points = np.column_stack(np.where(echoes))
    index = cKDTree(points)
    for i, win in enumerate(nd.find_objects(labels), 1):
        if any(s.start == 0 or s.stop == n for s, n in zip(win, red.shape)):
            continue
        inside = labels[win] == i
        area = inside.sum()
        length = max(inside.shape)
        if not (2 <= area <= 120 and length <= 12 and area >= 0.30 * length**2):
            continue
        if red[win][inside].min() > 108 or ndvi[win][inside].max() < 0.22:
            continue
        if contrast[win][inside].mean() < 36:
            continue
        offset = np.array([s.start for s in win])
        center = offset + np.argwhere(inside).mean(0)
        # Skip the riparian woodland behind the factory. The islands here
        # are fragments of a single mature canopy at different heights.
        if center[0] + Y0 < 300 and center[1] + X0 > 285:
            continue
        # Registration of isolated trees in this ortho places their laser
        # centroids about 1 m down the runway and half a metre to the right.
        # Centre the search there. Actual return locations place the trunk.
        radius = np.sqrt(area / np.pi)
        hits = points[index.query_ball_point(center + [1.0, 0.5], radius + 0.8)]
        if not len(hits):
            continue
        echo = tuple(hits.T)
        peak = h[echo].max()
        if peak < 1.8 or multiple[echo].sum() < 2:
            continue
        # Assume similar radial and leader extension since the earlier
        # survey. The latter is an estimate, bounded for merged canopies.
        spread = np.sqrt(len(hits) / np.pi)
        growth = np.clip(radius - spread, 0, 2)
        yield (*np.mean(hits + 0.5, axis=0), peak + growth, radius)


def revisit(crowns, spectra, top, ground, multiple):
    """Update isolated measured stems or offer new ones for clearance checks."""
    offset = np.array([s.start for s in WINDOW])
    existing = cKDTree(crowns[:, :2])
    keep = np.ones(len(crowns), dtype=bool)
    fresh = []
    for y, x, height, radius in islands(spectra, top, ground, multiple):
        root = offset + [y, x]
        near = existing.query_ball_point(root, radius + 3.0)
        if near:
            if len(near) != 1:
                continue
            j = near[0]
            prev = crowns[j]
            # Require one unambiguous counterpart. Preserve its measured
            # root and allow for the growth of its previously smaller cap.
            if not keep[j] or np.linalg.norm(root - prev[:2]) > 2.5 or radius <= prev[3]:
                continue
            keep[j] = False
            root = prev[:2]
            height = max(height, prev[2])
            radius = min(radius, 2.4 * prev[3])
        fresh.append((*root, height, radius))
    print(f"{(~keep).sum()} resized, {len(fresh) - (~keep).sum()} new planting candidates")
    return crowns[keep], np.array(fresh).reshape(-1, 4)
