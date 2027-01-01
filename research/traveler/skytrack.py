"""Short baseline skyline tracks, independent of pavement marking detection."""

import argparse
from itertools import pairwise
from pathlib import Path

import cabin
import cv2 as cv
import numpy as np
from scipy import sparse
from scipy.spatial.transform import Rotation


def view(poses):
    return Rotation.from_euler("ZXY", poses[:, 3:6] * [-1, 1, 1]).as_matrix()


def rays(uv):
    t = (uv - [959.5, 539.5]) / 1575.0
    return np.stack((t[..., 0], np.ones(t.shape[:-1]), -t[..., 1]), axis=-1)


def image(v):
    return v[..., [0, 2]] * [1575.0, -1575.0] / np.maximum(0.05, v[..., 1:2]) + [959.5, 539.5]


def exclusion(path):
    # The patch used by optical flow must stay away from the cabin.
    # Expand once in tile space, then test both ends of a match.
    mask = np.fromfile(path, dtype=np.uint8).reshape(cabin.N, 135, 240)
    for frame in mask:
        cv.dilate(frame, np.ones((5, 5), np.uint8), dst=frame)
    return mask


def exterior(mask, points):
    x, y = np.floor((points + 0.5) * 0.125).astype(int).T
    return mask[y.clip(0, 134), x.clip(0, 239)] == 0


def clear(track, pos):
    # Reject the full propeller swath at the observation time.
    uv = (pos - [959.5, 539.5]) / 1575.0
    t = uv / np.sqrt(1.0 + (2.0 / 3.0) * np.sum(uv**2, axis=-1, keepdims=True))
    phase = track[12] + t @ track[13:15]
    cabin = Rotation.from_rotvec(track[[6, 8, 7]] * [1, 1, -1]).as_matrix()
    ray = rays(pos) @ cabin
    offset = -track[[9, 11, 10]] * [1, 1, -1] @ cabin - np.array([0.1397132, 2.2502174, -0.6259806])
    axis = [-0.0843907, 0.9964279, 0.0031116]
    right = [0.9964327, 0.0843911, 0.0]
    relative = offset - (offset @ axis) / (ray @ axis)[:, None] * ray
    radial = (relative @ right) * np.cos(phase) - (relative @ np.cross(right, axis)) * np.sin(phase)
    return (np.sum(relative**2, axis=1) > 1.002) | (abs(radial) > 0.177)


def tracks(frames, seed, pose, cabin_mask, stride=1):
    rotations = view(pose)
    opt = {
        "winSize": (23, 19),
        "maxLevel": 2,
        "criteria": (3, 14, 0.01),
        "flags": cv.OPTFLOW_USE_INITIAL_FLOW,
    }
    result = []
    left, right = 306, 1892
    for i in range(len(pose) - stride):
        j = i + stride
        _, pitch, bank = pose[i, 3:]

        def horizon(x, pitch=pitch, bank=bank):
            return 539.5 + (1575.0 * np.tan(pitch) - np.sin(bank) * (x - 959.5)) / np.cos(bank)

        lim = horizon(np.array([left, right]))
        top = max(0, int(np.min(lim)) - 130)
        bottom = min(1080, int(np.max(lim)) + 85)
        if bottom - top < 80:
            continue
        origin = np.float32([left, top])
        a = frames[i, top:bottom, left:right]
        b = frames[j, top:bottom, left:right]
        dx = horizon(np.arange(left, right))
        dy = np.arange(top, bottom)[:, None] - dx
        mask = np.uint8((dy < 11.0) & (dy > -86.0))
        key = cv.goodFeaturesToTrack(a, 220, 0.002, 9, blockSize=9, mask=mask)
        if key is None:
            continue
        p = key.reshape(-1, 2) + origin
        take = (
            exterior(cabin_mask[i], p)
            & clear(seed[i], p)
            & (p[:, 0] > left + 25)
            & (p[:, 0] < right - 25)
        )
        if take.sum() < 4:
            continue
        p = p[take]
        xy = p - origin
        r = rays(p) @ rotations[i].T @ rotations[j]
        predict = np.float32(image(r)) - origin
        match, ok, err = cv.calcOpticalFlowPyrLK(a, b, xy, predict.copy(), **opt)
        back, good, _ = cv.calcOpticalFlowPyrLK(b, a, match, xy.copy(), **opt)
        sym = np.linalg.norm(back - xy, axis=1)
        valid = (
            (ok * good).ravel().astype(bool)
            & (sym < 0.82)
            & (err.ravel() < 6.0)
            & clear(seed[j], match + origin)
            & exterior(cabin_mask[j], match + origin)
        )
        valid &= (match[:, 0] > 13) & (match[:, 0] < a.shape[1] - 13)
        valid &= (match[:, 1] > 13) & (match[:, 1] < a.shape[0] - 13)
        xx = np.full(valid.sum(), i)
        result.append(
            np.column_stack(
                (xx, xx + stride, p[valid], match[valid] + origin, err.ravel()[valid], sym[valid])
            )
        )
    return np.concatenate(result)


def bearings(pose, obs):
    mats = view(pose)

    def ray(i, point):
        v = np.einsum("nij,nj->ni", mats[i], rays(point))
        return 1575 * np.column_stack(
            (np.arctan2(v[:, 0], v[:, 1]), np.arctan2(v[:, 2], np.hypot(v[:, 0], v[:, 1])))
        )

    return ray(obs[:, 0].astype(int), obs[:, 2:4]), ray(obs[:, 1].astype(int), obs[:, 4:6])


def select(frames, obs):
    k, j = obs[:, :2].astype(int).T

    def step(k, p):
        u, v = np.rint(p).astype(int).T
        a = np.median(frames[k[:, None], v[:, None] - np.array([12, 18, 23]), u[:, None]], axis=1)
        b = np.median(frames[k[:, None], v[:, None] + np.array([9, 15, 19]), u[:, None]], axis=1)
        return (a > 182.0) & (a - b >= 18) & (b > 77.0)

    return step(k, obs[:, 2:4]) & step(j, obs[:, 4:6])


def sky(pose, k, points):
    basis = view(pose)
    frame = basis[k]
    r = np.einsum("nij,nj->ni", frame, rays(points))
    # Rectify the observed correspondences in the same scan model used
    # by the game. A distant direction is fixed over one sensor read.
    back = np.einsum("nji,nj->ni", basis[np.maximum(0, k - 1)], r)
    t = (points - [959.5, 539.5]) / 1575.0
    factor = (
        -0.01281 * 30 * t[:, :1] / np.sqrt(1.0 + (2.0 / 3.0) * np.sum(t**2, axis=1, keepdims=True))
    )
    delta = factor * (points - image(back))
    corrected = points - delta / np.sqrt(1.0 + np.sum(delta**2, axis=1, keepdims=True) / 25)
    r = np.einsum("nij,nj->ni", frame, rays(corrected))
    x, y, z = r.T
    h = np.hypot(x, y)
    angle = np.stack((np.arctan2(x, y), np.arctan2(z, h)), axis=-1)
    # Derivative of world bearing with respect to a small world rotation.
    s, c = x / h, y / h
    gradient = np.zeros((len(k), 2, 3))
    gradient[:, 0] = np.column_stack((s * z / h, c * z / h, np.full(len(k), -1.0)))
    gradient[:, 1] = np.column_stack((c, -s, np.zeros(len(k))))
    yaw = pose[k, 3]
    rot = np.zeros((len(k), 3, 3))
    rot[:, 2, 0] = -1.0
    rot[:, 0, 1] = np.cos(yaw)
    rot[:, 1, 1] = -np.sin(yaw)
    rot[:, :, 2] = frame[:, :, 1]
    slope = gradient @ rot
    return angle * 1575.0, slope * 1575.0


def sky_observations(pose, pairs, inverse_range=None):
    i, j = pairs[:, :2].astype(int).T
    r, first = sky(pose, i, pairs[:, 2:4])
    s, last = sky(pose, j, pairs[:, 4:6])
    # A finite viewing range induces parallax along the projected
    # ground velocity. Marginalise one uncertain reciprocal range per
    # observation in the 2-D angular measurement, not a free yaw bias.
    a, b = (r / 1575.0).T
    x, y, z = (pose[j, :3] - pose[i, :3]).T
    along = x * np.sin(a) + y * np.cos(a)
    direction = (
        np.column_stack(
            ((y * np.sin(a) - x * np.cos(a)) / np.cos(b), along * np.sin(b) - z * np.cos(b))
        )
        * 1575.0
    )
    if inverse_range is None:
        range_prior = np.clip((pose[i, 2] - 10.0) / 26.0, 0.0, 1.0)
        inverse = (1.0 - range_prior) / 920.0 + range_prior / 3200.0
    else:
        inverse = inverse_range(pose, i, a)
    depth = direction * inverse[:, None]
    error = s - r - depth
    sigma = 0.47 + 0.12 * (j - i) + 0.19 * pairs[:, 6] + 0.34 * pairs[:, 7]
    inv = 1.0 / (sigma * sigma)
    cov = (
        np.eye(2)[None]
        - depth[:, :, None]
        * depth[:, None, :]
        / (0.48 * sigma**2 + np.sum(depth**2, axis=1))[:, None, None]
    )
    residual = np.einsum("ni,nij,nj->n", error, cov, error) * inv
    # Heavy-tailed skyline residuals include heat shimmer and foreground.
    v = inv / np.sqrt(1.0 + residual / 2.5)
    v /= np.maximum(1.0, np.bincount(i, v)[i] / 56.0)
    weight = cov * v[:, None, None]
    return error, np.concatenate((-first, last), axis=2), weight


def sky_terms(pose, samples, inverse_range=None):
    n = len(pose)
    normal = sparse.csr_matrix((n * 6, n * 6))
    rhs = np.zeros(n * 6)
    for pairs in samples:
        err, jac, w = sky_observations(pose, pairs, inverse_range)
        h = jac.transpose(0, 2, 1) @ w
        lhs = h @ jac
        g = (h @ err[:, :, None])[:, :, 0]
        step = int(pairs[0, 1] - pairs[0, 0])
        cuts = np.searchsorted(pairs[:, 0], np.arange(n - step + 1))
        blocks = np.array([lhs[a:b].sum(axis=0) for a, b in pairwise(cuts)])
        residual = np.array([g[a:b].sum(axis=0) for a, b in pairwise(cuts)])
        select = 6 * np.arange(n - step)[:, None] + [
            3,
            4,
            5,
            6 * step + 3,
            6 * step + 4,
            6 * step + 5,
        ]
        np.add.at(rhs, select, -residual)
        x, y = np.broadcast_arrays(select[:, :, None], select[:, None, :])
        normal += sparse.csr_matrix((blocks.ravel(), (x.ravel(), y.ravel())), shape=normal.shape)
    return normal, rhs


def report(pose, obs, inverse_range=None):
    """Report median drift per observed pair of frames on each axis."""
    error, _, _ = sky_observations(pose, obs, inverse_range)
    cuts = np.searchsorted(obs[:, 0], np.arange(len(pose)))
    keep = np.flatnonzero(np.diff(cuts) >= 7)
    if not len(keep):
        raise ValueError("No skyline observations")
    drift = np.array([np.median(error[cuts[k] : cuts[k + 1]], axis=0) for k in keep])
    values = np.percentile(np.abs(drift), [50, 90, 99, 100], axis=0).T
    print(
        len(keep),
        "frame pairs, horizontal, vertical p50 p90 p99 max (px at centre)",
        values.round(3).tolist(),
    )
    return values


def correspondences(frames, track, cabin_mask, stride):
    raw = tracks(frames, track, track[:, :6], cabin_mask, stride)
    good = select(frames, raw)
    if not good.any():
        raise ValueError("No correspondences")
    return raw[good]


def read(path):
    data = np.fromfile(path, dtype="<f4").astype(float).reshape(cabin.N, 16)
    if not np.all(np.isfinite(data)):
        raise ValueError("Invalid pose track")
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("match", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("prior", type=Path)
    parser.add_argument("fitted", type=Path)
    args = parser.parse_args()
    base = read(args.prior)
    result = read(args.fitted)
    frames = cabin.luma(args.match)
    mask = exclusion(args.mask)
    # Estimate both sets of correspondences from the same prior.
    # Neither baseline is used to fit the camera path.
    for step in (7, 13):
        test = correspondences(frames, base, mask, step)
        print("stride", step, "retained", len(test))
        for path, track in ((args.prior, base), (args.fitted, result)):
            print(path.name)
            report(track[:, :6], test)
