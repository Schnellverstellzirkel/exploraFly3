"""Find long, narrow barriers before inferring tree crowns from lidar."""

import numpy as np
from scipy import ndimage as nd


def direction(xy):
    p = xy.mean(axis=0)
    _, axes = np.linalg.eigh((xy - p).T @ (xy - p))
    along = axes[:, 1]
    return p, along, np.array([-along[1], along[0]])


def traces(points, heights):
    # Local voting can tolerate missing posts, corner junctions and a
    # bearing change. Resolve sub-degree orientation on the inlier strip.
    angles = np.arange(360) * np.pi / 360.0
    normals = np.column_stack([np.cos(angles), np.sin(angles)])
    while len(points) >= 20:
        projection = points @ normals.T
        bins = np.rint(projection - projection.min(axis=0)).astype(int)
        width = bins.max() + 3
        votes = np.bincount(
            (bins + np.arange(len(angles)) * width).ravel(), minlength=width * len(angles)
        ).reshape(len(angles), width)
        votes = votes[:, :-1] + votes[:, 1:]
        angle, line = np.unravel_index(votes.argmax(), votes.shape)
        if votes[angle, line] < 18:
            break
        chosen = np.abs(bins[:, angle] - line - 0.5) <= 0.51
        for radius in (1.5, 1.15, 0.95):
            if chosen.sum() < 8:
                break
            centre, axis, normal = direction(points[chosen])
            chosen = np.abs((points - centre) @ normal) <= radius
        if chosen.sum() < 8:
            break
        proj = (points[chosen] - centre) @ axis
        order = np.argsort(proj)
        for group in np.split(order, np.flatnonzero(np.diff(proj[order]) > 7.5) + 1):
            if len(group) < 18:
                continue
            q = points[chosen][group]
            z = heights[chosen][group]
            anchor, axis, normal = direction(q)
            distance = (q - anchor) @ axis
            lo, hi = distance.min() - 0.5, distance.max() + 0.5
            width = hi - lo
            # Penalize shortcuts across gaps and lines through shrubbery.
            support = len(np.unique(np.floor(distance - lo).astype(int))) / width
            if (
                width < 23
                or support < 0.63
                or np.std((q - anchor) @ normal) > 0.50
                or np.percentile(z, 85) - np.percentile(z, 15) > 0.49
            ):
                continue
            yield np.r_[anchor + axis * lo, anchor + axis * hi, np.median(z)]
        # A two-cell survey band can otherwise be split into two parallel
        # estimates with slightly different support.
        clear = np.abs((points - centre) @ normal) <= 1.65
        points, heights = points[~clear], heights[~clear]


def barriers(height):
    high = height > 1.3
    mid = (height > 1.65) & (height < 3.6)
    narrow = mid & (nd.uniform_filter(high, 9, output=np.float32) < 0.36)
    labels, _ = nd.label(nd.maximum_filter(narrow, 5))
    count = np.bincount(labels[narrow], minlength=labels.max() + 1)
    occupied = np.zeros_like(height, dtype=bool)
    sections = []
    for i, roi in enumerate(nd.find_objects(labels), 1):
        if count[i] < 20:
            continue
        v, u = np.nonzero(narrow[roi] & (labels[roi] == i))
        points = np.column_stack([u, v]) + 0.5
        for segment in traces(points, height[roi][v, u]):
            a, b = segment[:2], segment[2:4]
            axis = (b - a) / np.linalg.norm(b - a)
            cells = np.column_stack(np.nonzero(mid[roi])[::-1]) + 0.5
            rel = cells - a
            t = rel @ axis
            hit = (
                (t >= -1)
                & (t <= np.linalg.norm(b - a) + 1)
                & (np.abs(rel @ [-axis[1], axis[0]]) < 1.6)
            )
            occupied[roi][tuple(cells[hit, ::-1].astype(int).T)] = True
            sections.append(segment + np.array([roi[1].start, roi[0].start] * 2 + [0]))
    return np.asarray(sections, dtype=float).reshape(-1, 5), occupied
