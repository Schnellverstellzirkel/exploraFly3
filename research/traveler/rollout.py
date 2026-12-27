"""Fit one continuous world-space camera path to surveyed paint contours."""

import argparse
from itertools import pairwise
from pathlib import Path

import cabin
import cv2 as cv
import grade
import markings
import numpy as np
import skytrack
from contours import unmasked
from runway import elevation
from scipy import sparse
from scipy.sparse.linalg import spsolve
from scipy.spatial.transform import Rotation


def transform(poses, points):
    v = points[None, :, :] - poses[:, None, :3]
    local = v @ skytrack.view(poses)
    uv = skytrack.image(local)
    return uv + cabin.rolling_offset(uv), local[:, :, 1]


class Survey:
    def __init__(self, ground):
        s = grade.main
        self.fit = s.fit(*s.observations(ground))
        self.strokes = markings.main_strip().spans().astype(float)

    def z(self, x, y):
        return grade.main.surface(self.fit, x, y)

    def terrain(self, points):
        return np.column_stack((points, self.z(*points.T)))

    def outline(self):
        points = []

        # Directed segments with the painted interior on their left.
        def line(a, b, step, kind):
            d = b - a
            n = max(3, round(np.linalg.norm(d) / step))
            t = (np.arange(n) + 0.5) / n
            points.append(
                np.column_stack((a + t[:, None] * d, np.tile(d / n, (n, 1)), np.full(n, kind)))
            )

        for a, b, l, r, u, v in self.strokes:
            if a > 1010.0:
                continue
            w = max(r - l, v - u)
            h = b - a
            loop = np.array([[l, a], [r, a], [v, b], [u, b]])
            for j in range(4):
                first, last = loop[j], loop[(j + 1) % 4]
                if (first == last).all():
                    continue
                if h > 20 and w > 4:
                    kind = 4  # aiming blocks
                elif h > 20 and w <= 1:
                    kind = 2 if j % 2 == 0 else 1  # centreline
                else:
                    kind = 3  # threshold bars, arrows and digits
                line(first, last, 0.22 if j % 2 == 0 else (1.1 if h > 23.0 else 0.56), kind)
        for side in (-1, 1):
            edge = np.array([[side * grade.main.half, 0.0], [side * grade.main.half, 1024.0]])
            if side < 0:
                edge = edge[::-1]
            line(*edge, 2.0, 5)

        rows = np.concatenate(points)
        pos, tangent = rows[:, :2], rows[:, 2:4]
        exterior = pos + 0.001 * tangent[:, ::-1] * [1, -1]
        x, y = exterior.T
        covered = np.zeros(len(rows), dtype=bool)
        for a, b, l, r, u, v in self.strokes:
            t = (y - a) / (b - a)
            covered |= (t >= 0) & (t <= 1) & (x >= l + (u - l) * t) & (x <= r + (v - r) * t)
        keep = (~covered) | (rows[:, 4] == 5)
        mid = self.terrain(pos[keep])
        return mid, self.terrain((pos + tangent * 0.5)[keep]), rows[keep, 4].astype(int)


def jacobian(q, world, normal, frame):
    # Gradient of pixel displacement in the requested normal direction.
    a = q[frame, 3]
    mat = skytrack.view(q)[frame]
    v = world - q[frame, :3]
    x, y, z = np.einsum("ni,nij->nj", v, mat).T
    jx = 1575 * normal[:, 0] / y
    jz = -1575 * normal[:, 1] / y
    jy = -(jx * x + jz * z) / y
    g = np.einsum("ij,ikj->ik", np.column_stack((jx, jy, jz)), mat)
    h = np.cross(g, v)
    # euler yaw about -Z, pitch about rotated X, bank about forward.
    return np.column_stack(
        (-g, -h[:, 2], np.cos(a) * h[:, 0] - np.sin(a) * h[:, 1], np.sum(h * mat[:, :, 1], axis=1))
    )


def initial_path(track, layout):
    """Start with an earlier solution. It assumed almost constant speed
    down the runway. Keep its AGL and allow a glide into a slower roll.
    These are starting values for this recording, not live dynamics.
    """
    pose = track[:, :6].copy()
    elapsed = np.maximum(0.0, np.arange(len(track)) / 30.0 - 18.0)
    h = pose[:, 2] - elevation(pose[:, 1])
    # Seed with a constant deceleration over the flare, followed by
    # a reduced forward speed. Allow the wheels to drift to the right.
    pose[:, 1] -= 0.60 * (elapsed**2 - np.maximum(elapsed - 8.0, 0.0) ** 2)
    u = np.clip(elapsed / 1.35, 0.0, 1.0)
    pose[:, 0] += u * (2.0 - u) * (-0.35 + 0.215 * np.maximum(elapsed - 4.5, 0.0) - pose[:, 0])
    pose[:, 2] = h + layout.z(pose[:, 0], pose[:, 1])
    return pose


def edges(q, frames, outline, mask, window):
    raw, offset, kind = outline
    normal_blocks = []
    end = len(q)
    for s in range(0, end, 32):
        base = max(0, s - 1)
        batch = q[base : min(end, s + 32)]
        take = (raw[:, 1] > batch[:, 1].min() + 4.0) & (raw[:, 1] < batch[:, 1].max() + 720.0)
        pts = raw[take]
        tags = kind[take]
        uv, dist = transform(batch, pts)
        near, _ = transform(batch, offset[take])
        tangent = 2.0 * (near - uv)
        step = np.linalg.norm(tangent, axis=2)
        x, y = uv.transpose(2, 0, 1)
        keep = (
            (dist > 6.0) & (step > 0.21) & (y > 351.0) & (y < 1060.0) & (x > 210.0) & (x < 1860.0)
        )
        keep[: s - base] = False
        keep &= (tags != 5) | ((x < 710.0) | (x > 1100.0))
        for j in range(len(batch)):
            keep[j] &= unmasked(base + j, uv[j])
            keep[j] &= skytrack.exterior(mask[base + j], uv[j])
        where, j = np.nonzero(keep)
        if not len(j):
            normal_blocks.extend(np.zeros((len(batch) - (s - base), 6, 7)))
            continue
        f = base + where
        pos = uv[where, j]
        w = step[where, j]
        directions = tangent[where, j, ::-1] * [1, -1] / w[:, None]
        tag = tags[j]
        invert = (tag == 5) & (pts[j, 0] > 0)
        directions[invert] *= -1
        radius = np.where(tag == 5, min(window, 16), window)
        amount, contrast = measure(frames, f, pos, directions, radius, tag)
        weight = np.minimum(1.0, w / 5.0) * contrast
        # The longitudinal speed is constrained by the ends of the stripes.
        # Avoid drowning those votes in the closely spaced points on their sides.
        weight *= np.array([0.0, 1.0, 1.95, 0.49, 0.79, 0.43])[tag]
        scale = max(2.5, window * 0.55)
        weight /= 1.0 + (amount / scale) ** 2
        jac = jacobian(batch, pts[j], directions, where)
        entries = np.column_stack((jac, amount))
        cuts = np.searchsorted(f, np.arange(s, s + len(batch) - (s - base) + 1))
        for a, b in pairwise(cuts):
            normal_blocks.append((entries[a:b, :6].T * weight[a:b]) @ entries[a:b])
    return np.stack(normal_blocks)


def measure(frames, f, pos, directions, radius, kind):
    window = int(radius.max())
    offsets = np.arange(-window - 5, window + 6, dtype="f")
    samples = np.empty((len(f), len(offsets)), "f")
    frame, cuts = np.unique(f, return_index=True)
    for k, i, j in zip(frame, cuts, np.r_[cuts[1:], len(f)], strict=True):
        p = pos[i:j, None].astype("f") + directions[i:j, None].astype("f") * offsets[None, :, None]
        samples[i:j] = cv.remap(frames[k], p, None, cv.INTER_LINEAR, borderMode=cv.BORDER_REPLICATE)
    # Opposite differences, in the direction of increasing brightness.
    z = cv.GaussianBlur(samples, (5, 1), 0.94)
    grad = (z[:, 7:-3] - z[:, 3:-7]) * 0.64 + (z[:, 9:-1] - z[:, 1:-9]) * 0.36
    axis = offsets[5:-5]
    verge = kind == 5
    scale = np.where(verge, 18.0, 15.0)[:, None]
    strength = np.maximum(0.0, grad / scale)
    strength = np.minimum(strength, 1.5)
    penalty = np.minimum(
        1.0, np.maximum(0.0, (z[:, 1:-9] - np.where(verge, 105.0, 108.0)[:, None]) / 15.0)
    )
    penalty *= np.minimum(1.0, np.maximum(0.0, (229.0 - z[:, 9:-1]) / 14.0))
    score = strength * penalty * np.exp(-1.6 * (axis[None, :] / radius[:, None]) ** 2)
    indices = score.argmax(1)
    peak = score[np.arange(len(f)), indices]
    # Subpixel centre of the edge, with the prior removed.
    dx = axis[None, :] - axis[indices, None]
    weights = np.maximum(grad, 0.0) * np.exp(-0.5 * (dx / 2.5) ** 2)
    delta = axis[indices] + np.sum(weights * dx, axis=1) / np.maximum(0.001, weights.sum(1))
    conf = np.clip((peak - 0.195) * 1.12, 0.0, 1.0)
    return delta, conf


def prior(init, seed):
    n = len(init)
    ty = init[:, 1]
    strength = np.clip((ty + 85) / 330.0, 0.0, 1.0)[:, None]
    sigma = (1.0 - strength) * [1.4, 4.0, 1.4, 0.004, 0.0022, 0.005] + strength * [
        0.67,
        4.0,
        0.23,
        0.02,
        0.004,
        0.008,
    ]
    p = sparse.diags((1.0 / sigma**2).ravel())
    d1 = sparse.diags([-1.0, 1.0], [0, 1], (n - 1, n))
    d2 = sparse.diags([1.0, -2.0, 1.0], [0, 1, 2], (n - 2, n))
    speed = np.array([0.03, 0.052, 0.025, 0.0027, 0.0025, 0.004])
    accel = np.array([0.0011, 0.0013, 0.0013, 0.00027, 0.00046, 0.00064])
    first = sparse.kron(d1.T @ d1, sparse.diags(speed**-2))
    second = sparse.kron(d2.T @ d2, sparse.diags(accel**-2))
    # Smooth the aircraft frame. The camera may rotate or shift at any
    # time relative to it, including a digitally stabilised crop.
    world = Rotation.from_euler("ZXY", init[:, 3:6] * [-1, 1, 1])
    relative = Rotation.from_rotvec(seed[:, [6, 8, 7]] * [1, 1, -1])
    mount = world * relative
    rest = np.empty_like(init)
    rest[:, 3:] = init[:, 3:] - mount.as_euler("ZXY") * [-1, 1, 1]
    rest[:, :3] = -world.apply(seed[:, [9, 11, 10]] * [1, 1, -1])
    vel = rest.copy()
    vel[:, :3] = init[:, :3]
    return (p + first + second).tocsr(), (
        p @ init.ravel() + first @ vel.ravel() + second @ rest.ravel()
    )


def samples(S):
    x = []
    y = []
    w = []
    tag = []
    ds = []
    for a, b, l, r, u, v in S.strokes:
        if b - a < 6.0 or a > 940.0:
            continue
        ww = min(v - u, r - l)
        if ww < 0.3:
            continue
        group = (
            0
            if ww < 0.7
            else (1 if ww < 1.10 else (2 if ww > 4.0 else 3 if a >= 219 and b <= 266 else 4))
        )
        n = (12, 16, 12, 8, 7)[group]
        t = np.linspace(0.09, 0.91, n)
        yy = a + (b - a) * t
        xx = 0.5 * (l + r + (u + v - l - r) * t)
        x.extend(xx)
        y.extend(yy)
        w.extend([ww] * n)
        tag.extend([group] * n)
        ds.extend([(b - a) / n] * n)
    xy = np.column_stack((x, y))
    return (
        S.terrain(xy),
        S.terrain(xy + np.column_stack((w, np.zeros(len(w))))),
        S.terrain(xy + [0, 1.0]),
        np.array(tag),
        np.array(ds),
    )


def likelihood(frames, pose, S, mask, radius):
    target, right, forward, tag, stride = samples(S)
    uv, depth = transform(pose, target)
    v, _ = transform(pose, right)
    z, _ = transform(pose, forward)
    fit = np.zeros((len(frames), 5, 2 * radius + 1))
    shifts = np.arange(-radius, radius + 1, dtype="f")
    for k in range(len(frames)):
        x, y = uv[k].T
        tangent = z[k] - uv[k]
        amount = tangent[:, 1]
        width = (
            v[k, :, 0]
            - x
            - tangent[:, 0] * (v[k, :, 1] - y) / np.where(abs(amount) > 1.0e-5, amount, 1.0e-5)
        )
        height = abs(amount) * stride
        visible = (
            (depth[k] > 7.0)
            & (depth[k] < 1100.0)
            & (width > 0.5)
            & (width < 250.0)
            & (height > 0.125)
            & (x > 220)
            & (x < 1660)
            & (y > 361)
            & (y < 1040)
        )
        visible &= skytrack.exterior(mask[k], uv[k])
        if not visible.any():
            continue
        c = tag[visible]
        w = width[visible].astype("f")
        h = height[visible].astype("f")
        # Predict the lateral position of every longitudinal stroke
        # under each trial yaw, and integrate its inner and outer evidence.
        p = uv[k, visible].astype("f")
        d = (p - [959.5, 539.5]).astype("f") / 1575.0
        du = shifts[None, :] * (1.0 + d[:, 0:1] ** 2)
        dv = shifts[None, :] * (d[:, 0:1] * d[:, 1:2] - pose[k, 5])
        xp = p[:, 0, None] + du
        yp = p[:, 1, None] + dv

        def at(offset, xp=xp, yp=yp, k=k):
            return cv.remap(
                frames[k], (xp + offset[:, None]).astype("f"), yp.astype("f"), cv.INTER_LINEAR
            ).astype("f")

        side = np.maximum(3.0, 0.5 * w + np.clip(0.365 * w, 2.4, 8.5))
        inside = 0.3333333 * (at(0.0 * w) + at(-0.296 * w) + at(0.296 * w))
        a = at(-side)
        b = at(side)
        peak = inside - 0.5 * (a + b)
        supported = np.clip((np.minimum(a, b) - 108) / 17, 0.0, 1.0) * np.clip(
            (inside - 136) / 16.0, 0.0, 1.0
        )
        # If one flank is obscured by the propeller or bright glare, it
        # should not turn into a highly reliable lateral observation.
        comp = np.clip(peak - 0.265 * abs(a - b), -14.0, 21.0) * supported
        mass = np.minimum(1.0, h / 3.0) * np.minimum(1.0, w / 3.0)
        for t in range(5):
            good = c == t
            if good.any():
                norm = 1.0 / max(4.0, mass[good].sum())
                fit[k, t] = (mass[good] @ comp[good]) * norm
    return fit


def infer(q, seed, samples, fit):
    # Evaluate a trajectory of shifts. Heading in the cabin moves
    # continuously, even when the head turns or a blade masks one group.
    f = np.einsum("ijk,j->ik", fit, [1.0, 1.0, 0.92, 1.3, 0.52])
    shifts = np.arange(f.shape[1]) - f.shape[1] // 2
    body = Rotation.from_matrix(skytrack.view(q)) * Rotation.from_rotvec(
        seed[:, [6, 8, 7]] * [1, 1, -1]
    )
    yaw = -body.as_euler("ZXY")[:, 0]
    c = np.diff(yaw) * 1575.0
    r, s = skytrack.bearings(q, samples)
    motion = s[:, 0] - r[:, 0]
    counts = np.searchsorted(samples[:, 0], np.arange(len(q)))
    prediction = c.copy()
    for i, (l, h) in enumerate(pairwise(counts)):
        if h - l > 4:
            prediction[i] = np.median(motion[l:h])
    # Dynamic programming over integer shifts followed by a continuous
    # joint adjustment. Huber transitions tolerate ambiguous camera turns.
    cost = (shifts[None, :] / 20.0) ** 2 * 0.72 - f
    prev = np.zeros(cost.shape, np.int32)
    d = shifts[None, :] - shifts[:, None]
    for k in range(1, len(q)):
        transition = 1.35 * np.sqrt(1.0 + ((d - prediction[k - 1]) / 1.45) ** 2)
        transition += 0.58 * np.sqrt(1.0 + ((d - c[k - 1]) / 2.3) ** 2)
        state = cost[k - 1, :, None] + transition
        prev[k] = state.argmin(0)
        cost[k] += state.min(0)
    idx = np.zeros(len(q), np.int32)
    idx[-1] = cost[-1].argmin()
    for k in range(len(idx) - 1, 0, -1):
        idx[k - 1] = prev[k, idx[k]]
    delta = shifts[idx]
    return delta, f[np.arange(len(q)), idx]


def station_targets(q, frames, layout):
    n = len(q)
    marks = layout.strokes
    bars = marks[
        (marks[:, 0] > 215.0) & (marks[:, 0] < 221.0) & ((marks[:, 1] - marks[:, 0]) > 43.0)
    ]
    blocks = marks[
        (marks[:, 0] >= 524) & (marks[:, 0] < 528) & ((marks[:, 1] - marks[:, 0]) > 43.0)
    ]
    out = []
    for group in [bars, blocks]:
        a, b, l, r, u, v = group.T
        mid = layout.terrain(np.column_stack(((l + r + u + v) * 0.25, 0.5 * (a + b))))
        tip = layout.terrain(np.column_stack(((l + r) * 0.5, a)))
        end = layout.terrain(np.column_stack(((u + v) * 0.5, b)))
        centre, _ = transform(q, mid)
        p0, _ = transform(q, tip)
        p1, _ = transform(q, end)
        # Match bright intervals along their projected axes with far
        # and near shoulders. This measures the low-frequency error
        # in pitch independently of the slanted edge normals.
        length = p0[:, :, 1] - p1[:, :, 1]
        slope = (p0[:, :, 0] - p1[:, :, 0]) / np.maximum(0.05, length)
        t = np.arange(-24, 25, dtype="f")

        def probe(k, length=length, p0=p0, p1=p1, group=group, t=t, slope=slope):
            span = length[k, :, None, None]
            sample = (
                t[None, :, None] + np.array([-0.62, -0.28, 0.0, 0.28, 0.62])[None, None, :] * span
            )
            xy = 0.5 * (p0[k] + p1[k])
            h = xy[:, 1, None, None] + sample
            x = xy[:, 0, None, None] + sample * slope[k, :, None, None]
            reads = np.stack((x, h), axis=-1).astype("f")
            pix = (
                cv.remap(frames[k], reads.reshape(len(group), -1, 2), None, cv.INTER_LINEAR)
                .reshape(len(group), len(t), -1)
                .astype("f")
            )
            contrast = pix[:, :, 1:4].mean(2) - 0.5 * (pix[:, :, 0] + pix[:, :, 4])
            mask = np.minimum(pix[:, :, 0], pix[:, :, 4]) > 132
            response = (contrast - 0.22 * abs(pix[:, :, 0] - pix[:, :, 4])) * mask
            return response

        r = np.stack([probe(k) for k in range(n)])
        r *= np.exp(-0.5 * (t[None, None, :] / 6.0) ** 2)
        w = np.clip((np.max(r, axis=2) - 6.0) / 18.0, 0.0, 1.0)
        w *= np.minimum(1.0, length / 7.0)
        ix = t[np.argmax(r, axis=2)]
        weights = np.maximum(r, 0) * np.exp(-0.5 * ((t[None, None, :] - ix[:, :, None]) / 1.8) ** 2)
        shift = (weights @ t) / np.maximum(0.001, weights.sum(2))
        anchor = centre.copy()
        anchor[:, :, 1] += shift
        out.append((mid, anchor, w))
    return out


def initialise(q, seed, frames, layout, mask, pairs):
    f = likelihood(frames, q, layout, mask, radius=125)
    shift, value = infer(q, seed, pairs[0], f)
    q = q.copy()
    q[:, 3] -= shift / 1575.0
    count = np.count_nonzero(q[:, 1] < 115.0)
    pose = q[:count]
    # The complete pattern provides one yaw-sensitive bearing on
    # approach, including intervals with only a few pixels per bar.
    centre = layout.terrain(np.array([[0.15, 242.79]]))
    initial = transform(pose, centre)[0]
    xw = np.clip((value[:count] - 5.0) / 18.0, 0.0, 1.0)
    guide = station_targets(pose, frames, layout)
    return q, (centre, initial, xw, guide)


def anchor_blocks(q, anchors):
    centre, initial, xw, guide = anchors
    n = len(initial)
    pose = q[:n]
    target = np.zeros((n, 6, 7))

    def add(mid, goals, weights, axis, confidence):
        projection = transform(pose, mid)[0]
        k, j = weights.nonzero()
        normal = np.broadcast_to(np.eye(2)[axis], (len(k), 2))
        jac = jacobian(pose, mid[j], normal, k)
        residual = goals[k, j, axis] - projection[k, j, axis]
        w = confidence * weights[k, j] / np.sqrt(1.0 + (residual / 2.5) ** 2)
        update = w[:, None, None] * jac[:, :, None] * np.column_stack((jac, residual))[:, None, :]
        np.add.at(target, k, update)

    add(centre, initial, xw[:, None], 0, 18.0)
    for mid, goals, weights in guide:
        add(mid, goals, weights, 1, 6.0)
    return target


def solve(seed, frames, layout, mask, pairs):
    steps = (16, 14, 12, 10, 9, 8, 7, 6, 6, 5, 5, 5)
    rough = initial_path(seed, layout)
    q0, anchors = initialise(rough, seed, frames, layout, mask, pairs)
    q = q0.copy()
    H, b = prior(q0, seed)
    marks = layout.outline()
    n = len(q)
    for iteration, window in enumerate(steps):
        blocks = edges(q, frames, marks, mask, window)
        extra = anchor_blocks(q, anchors)
        blocks[: len(extra)] += extra
        fit = sparse.bsr_matrix(
            (blocks[:, :, :6], np.arange(n), np.arange(n + 1)), shape=H.shape
        ).tocsr()
        sky, delta = skytrack.sky_terms(q, pairs)
        dp = spsolve(
            H + fit + 2.35 * sky, blocks[:, :, 6].ravel() + b - H @ q.ravel() + 2.35 * delta
        ).reshape(n, 6)
        q += dp
        print(iteration, "largest updates (m/rad)", np.max(np.abs(dp), axis=0).round(5))
    if (
        not np.all(np.isfinite(q))
        or np.any(np.diff(q[:, 1]) <= 0.0)
        or np.any(q[:, 2] < layout.z(q[:, 0], q[:, 1]) + 1.0)
    ):
        raise ValueError("Invalid recovered trajectory")
    return q


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("match", type=Path)
    parser.add_argument("ground", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("prior", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    seed = skytrack.read(args.prior)
    frames = cabin.luma(args.match)
    layout = Survey(np.load(args.ground, mmap_mode="r"))
    mask = skytrack.exclusion(args.mask)
    pairs = [skytrack.correspondences(frames, seed, mask, step) for step in (1, 4)]
    seed[:, :6] = solve(seed, frames, layout, mask, pairs)
    seed.astype("<f4").tofile(args.output)
