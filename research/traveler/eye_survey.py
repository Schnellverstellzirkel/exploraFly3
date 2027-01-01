"""Stationary feature measurements for the AA-5 eye pose fit, native pilot Y' only."""

import re
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

from research.optics.chromatic import frames
from research.traveler import brow, cabin, compare, contours, foot

F = cabin.K[0, 0]
C = cabin.K[:2, 2]

# Reference bearings, initial distance and relative weight. The last
# fastener is recorded in the higher view. No point on the moving card,
# outside landscape, sun glint or blade shadow is a cabin landmark.
CORNERS = {
    "fastener": [(832, 126, 0.515, 5), (1029, 53, 0.525, 5)],
    "wire": [
        (804, 292, 0.53, 0),
        (847, 268, 0.54, 0.25),
        (886, 263, 0.54, 0),
        (1004, 224, 0.55, 0.25),
    ],
    "rail": [(1313, 23, 0.55, 3), (1441, 18, 0.58, 0)],
    "compass": [
        (1598, 139, 0.757, 0.4),
        (1677, 81, 0.683, 0.4),
        (1610, 169, 0.754, 0),
        (1629, 327, 0.747, 0.4),
        (1710, 284, 0.675, 0),
        (1711, 349, 0.722, 0),
        (1839, 316, 0.646, 0.4),
        (1877, 72, 0.658, 0),
        (1718, 56, 0.65, 0.4),
    ],
    "aerial": [(1854, 782, 0.96, 0.6), (1881, 782, 0.96, 0)],
    "receiver": [
        (1731, 897, 0.98, 0.5),
        (1828, 890, 0.894, 0),
        (1832, 941, 0.9, 0.5),
        (1798, 927, 0.915, 0),
        (1869, 872, 0.96, 0.5),
    ],
    "lead": [(1690, 931, 0.989, 0.45), (1728, 918, 0.96, 0), (1763, 932, 0.94, 0.45)],
    "stud": [(888, 1022, 1.04, 1), (1498, 916, 1.12, 1)],
    "third": [(1303, 137, 0.53, 0)],
}
EDGES = {"seal": 0.36, "flange": 0.30, "side": 0.15, "crest": 0.22, "joint": 0.38}


def project(seed, xyz):
    r = Rotation.from_rotvec(seed[:, 6:9]).as_matrix()
    x = (r @ xyz.T).transpose(0, 2, 1) + seed[:, None, 9:12]
    q = C + F * x[..., :2] / x[..., 2:]
    return q + cabin.rolling_offset(q)


def sections(path):
    # Read the same metric knots used by the engine, right / down / forward.
    text = Path(path).read_text()
    for part in ("seal", "flange", "side", "crest"):
        block = text.split(f"V3 {part}[]{{")[1].split("};")[0]
        rows = [
            np.fromstring(line, sep=",") for line in re.findall(r"\{([^{}]*)\}", block)
        ]
        yield part, np.stack(rows)[:, [0, 2, 1]] * [1, -1, 1]


def profiles(seed, knots):
    for name in EDGES:
        if name == "joint":
            p = brow.subdivision(foot.seam, foot.along)[:, [0, 2, 1]] * [1, -1, 1]
            take = np.flatnonzero((foot.along >= 0.12) & (foot.along < 0.686))[::10]
            offsets = foot.across
        else:
            curve = knots[name]
            p = brow.subdivision(curve, np.linspace(0, 1, 6 * (len(curve) - 1) + 1))
            take = np.arange(len(p))
            if name in ("seal", "flange"):
                take = take[p[:, 0] < 0.16]
            elif name == "crest":
                take = take[(p[:, 0] > -0.235) & (p[:, 0] < 0.546)]
            offsets = np.arange(-27, 28)
        q = project(seed, p)
        n = np.gradient(q, axis=1)[:, :, ::-1] * [-1, 1]
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        yield name, (p[take], q[:, take], n[:, take], offsets, [])


def response(name, samples, offsets):
    if name == "joint":
        return foot.crossings(samples)[0]
    # Subpixel peak of a signed derivative along the local projected normal.
    sign = 1 if name in ("seal", "crest") else -1
    g = sign * gaussian_filter1d(samples.astype("f"), 1.52, order=1, axis=-1)
    g = g * np.exp(-0.4 * (offsets / 22) ** 2)
    d, amp = contours.peak(g, offsets[0])
    center = np.rint(d).astype(int) - offsets[0]

    def at(j):
        col = np.clip(center + j, 0, len(offsets) - 1)
        return np.take_along_axis(samples, col[..., None], axis=-1)[..., 0]

    level = {"crest": 161, "side": 150}.get(name, 70)
    ok = (
        (abs(d) < 18)
        & (amp > (4 if name == "crest" else 6))
        & (at(-5) > 0)
        & (at(5) > 0)
        & (at(sign * 4) > level)
    )
    return np.where(ok, d, np.nan)


def grid(radius):
    s = np.arange(-radius, radius + 1)
    return np.stack(np.meshgrid(s, s), axis=2).astype("f")


def directions(seed):
    for name, points in CORNERS.items():
        ref = 826 if name == "third" else cabin.base
        x, y, z, _ = np.array(points).T
        uv = np.column_stack((x, y))
        r = Rotation.from_rotvec(seed[ref, 6:9]).as_matrix()

        def xyz(q, z=z, r=r, ref=ref):
            bearing = np.column_stack(((q - C) / F, np.ones(len(q))))
            return (bearing * z[:, None] - seed[ref, 9:12]) @ r

        # Back out the small readout shift before fitting a static bearing.
        pos = 2 * uv - project(seed, xyz(uv))[ref]
        yield ref, np.stack([xyz(pos + v) for v in ([0, 0], [1, 0], [0, 1])], axis=1)


def match(image, mask, predicted, patch, window):
    # Warp into the small patch's local frame before searching.
    c = predicted[0]
    radius = (len(window) - len(patch)) // 2
    if np.any(c < 16) or np.any(c >= 2 * C - 16):
        return
    affine = predicted[1:] - c
    coords = window @ affine.astype("f") + (c - 0.5).astype("f")
    roi = cv.remap(image, coords, None, cv.INTER_LINEAR, borderMode=cv.BORDER_REPLICATE)
    s = cv.matchTemplate(roi, patch, cv.TM_CCOEFF_NORMED)
    _, b, _, (x, y) = cv.minMaxLoc(s)
    if b < 0.76 or min(x, 2 * radius - x, y, 2 * radius - y) < 1:
        return
    dx = contours.quadratic(s[y, x - 1], b, s[y, x + 1])
    dy = contours.quadratic(s[y - 1, x], b, s[y + 1, x])
    pt = c + np.array([x - radius + dx, y - radius + dy]) @ affine
    u, v = np.floor(pt).astype(int)
    if (
        min(u, v, 1919 - u, 1079 - v) > 16
        and mask[v - 16 : v + 17, u - 16 : u + 17].all()
    ):
        return pt


def observe(movie, seed, knots, radius=14):
    refs, points = zip(*directions(seed), strict=True)
    ref = np.repeat(refs, [len(p) for p in points])
    xyz = np.vstack(points)
    q = project(seed, xyz.reshape(-1, 3)).reshape(len(seed), len(xyz), 3, 2)
    patch = {}
    for i in np.unique(ref):
        ((y, _, _),) = frames(movie, 118 + i / 30, 1)
        for j in np.flatnonzero(ref == i):
            patch[j] = cv.remap(
                y, grid(16) + (q[i, j, 0] - 0.5).astype("f"), None, cv.INTER_LINEAR
            )
    observed = np.full((len(seed), len(xyz), 2), np.nan)
    strips = dict(profiles(seed, knots)) if knots else {}
    masks = [compare.support(135), compare.support(0)]
    window = grid(16 + radius)
    for i, (y, _, _) in enumerate(frames(movie, 118, len(seed))):
        mask = masks[i < 135]
        for j, view in enumerate(q[i]):
            pt = match(y, mask, view, patch[j], window)
            if pt is not None:
                observed[i, j] = pt
        for _, uv, n, d, rows in strips.values():
            xy = (uv[i, :, None, :] + d[None, :, None] * n[i, :, None, :] - 0.5).astype(
                "f"
            )
            row = cv.remap(y, xy, None, cv.INTER_LINEAR)
            row[cv.remap(mask, xy, None, cv.INTER_LINEAR) < 255] = 0
            rows.append(row)
    data = {"points": xyz[:, 0], "observed": observed}
    for name, (p, _, n, d, rows) in strips.items():
        distance = response(name, np.stack(rows), d)
        use = np.count_nonzero(np.isfinite(distance), axis=0) > 60
        data[name] = p[use]
        data[name + "_normal"] = n[:, use]
        data[name + "_edge"] = distance[:, use]
    return data
