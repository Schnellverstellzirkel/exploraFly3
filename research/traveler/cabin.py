"""Camera-to-cabin measurements on the 1080p Kerrville landing.

Input is the native luma stream in the half-open interval [118, 149).
Camera coordinates are right, down, forward. Distances are in metres.
"""

from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.spatial.transform import Rotation as R

cv.setNumThreads(1)
N = 930
base = 390
K = np.array([[1575.0, 0.0, 960.0], [0.0, 1575.0, 540.0], [0.0, 0.0, 1.0]])


def luma(folder):
    return np.memmap(
        Path(folder) / "grumman.luma", mode="r", dtype=np.uint8, shape=(N, 1080, 1920)
    )


def unproject(p):
    p = np.asarray(p, dtype=float)
    return (
        np.column_stack(((p[:, :2] - K[:2, 2]) / K[0, 0], np.ones(len(p))))
        * p[:, 2, None]
    )


def image(x):
    return K[:2, 2] + K[0, 0] * x[:, :2] / x[:, 2, None]


def projected(p, pose):
    return image(R.from_rotvec(pose[:3]).apply(p) + pose[3:])


# Tie points on the fairing, overhead trim, wiring, compass and receiver.
# Nominal depths set the metric scale which is unobservable in one view.
anchors = np.array(
    [
        [832, 126, 0.515],
        [1029, 52, 0.524],
        [1312, 24, 0.524],
        [1431, 13, 0.555],
        [1595, 8, 0.561],
        [338, 7, 0.410],
        [513, 138, 0.445],
        [751, 54, 0.484],
        [110, 266, 0.330],
        [152, 282, 0.344],
        [122, 399, 0.33],
        [451, 438, 0.43],
        [664, 340, 0.505],
        [788, 305, 0.53],
        [837, 273, 0.538],
        [894, 263, 0.54],
        [975, 232, 0.55],
        [1086, 183, 0.55],
        [1213, 115, 0.556],
        [1598, 137, 0.742],
        [1677, 79, 0.715],
        [1611, 168, 0.753],
        [1628, 326, 0.750],
        [1709, 281, 0.687],
        [1709, 349, 0.687],
        [1837, 313, 0.672],
        [1882, 71, 0.67],
        [1781, 138, 0.685],
        [1798, 267, 0.686],
        [1728, 215, 0.687],
        [1821, 168, 0.685],
        [1853, 783, 0.720],
        [1883, 782, 0.715],
        [1738, 894, 0.675],
        [1825, 888, 0.65],
        [1690, 929, 0.641],
        [1768, 933, 0.64],
        [1832, 957, 0.639],
        [1505, 920, 0.660],
        [885, 1022, 0.628],
        [1088, 957, 0.656],
        [738, 1069, 0.58],
    ],
    float,
)


def matches(img, ref, uv, guess, sz=31):
    opt = {
        "winSize": (sz, sz),
        "maxLevel": 2,
        "criteria": (3, 14, 0.01),
        "flags": cv.OPTFLOW_USE_INITIAL_FLOW,
    }
    src = np.ascontiguousarray(uv, "f")
    dst, ok, err = cv.calcOpticalFlowPyrLK(
        ref, img, src, np.ascontiguousarray(guess, "f"), **opt
    )
    back, valid, _ = cv.calcOpticalFlowPyrLK(img, ref, dst, src.copy(), **opt)
    good = (ok * valid).ravel().astype(bool) & (err.ravel() < 19)
    good &= np.linalg.norm(back - src, axis=1) < 2.5
    good &= (
        (dst[:, 0] > 15) & (dst[:, 0] < 1904) & (dst[:, 1] > 15) & (dst[:, 1] < 1064)
    )
    good &= ~((dst[:, 0] < 573) & (dst[:, 1] < 128))
    good &= ~((dst[:, 0] > 1460) & (dst[:, 1] > 974))
    return dst, good


def contour():
    # Landmarks along inner edge of the seal. Interpolate by arc length
    # (not image x) to retain the almost vertical part of the bow.
    from scipy.interpolate import CubicSpline

    p = np.array(
        [
            [52, 1075, 0.328],
            [82, 975, 0.335],
            [143, 845, 0.350],
            [236, 715, 0.380],
            [353, 585, 0.417],
            [425, 520, 0.439],
            [500, 458, 0.461],
            [600, 386, 0.486],
            [675, 340, 0.502],
            [800, 269, 0.523],
            [900, 224, 0.537],
            [1000, 183, 0.55],
            [1100, 148, 0.554],
            [1200, 121, 0.557],
            [1300, 97, 0.558],
            [1450, 70, 0.552],
            [1600, 52, 0.543],
        ],
        float,
    )
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p[:, :2], axis=0), axis=1))]
    return unproject(CubicSpline(s, p)(np.linspace(0, s[-1], 87)))


def edge(frame, p, pose, radius):
    # Point-to-normal correspondences. Local contrast and distance down-
    # weight competing edges from the cable and glints outside the seal.
    q = projected(p, pose)
    n = np.gradient(q, axis=0)[:, ::-1] * [-1.0, 1.0]
    n /= np.linalg.norm(n, axis=1)[:, None]
    u = np.arange(-radius - 2, radius + 3)
    samples = q[:, None, :] + u[None, :, None] * n[:, None, :]
    lum = cv.remap(
        frame,
        samples.astype("f"),
        None,
        cv.INTER_LINEAR,
        borderMode=cv.BORDER_REPLICATE,
    ).astype(float)
    rise = (lum[:, 4:] - lum[:, :-4]) * 0.6 + (lum[:, 3:-1] - lum[:, 1:-3]) * 0.4
    rise *= np.exp(-0.6 * (u[2:-2] / radius) ** 2)
    j = 1 + np.argmax(rise[:, 1:-1], axis=1)
    i = np.arange(len(q))
    a, b, c = rise[i, j - 1], rise[i, j], rise[i, j + 1]
    sub = 0.5 * (c - a) / np.maximum(0.001, 2 * b - a - c)
    d = j - radius + sub
    xy = q + n * d[:, None]
    ok = (
        (b > 19)
        & (xy[:, 0] > 3)
        & (xy[:, 0] < 1916)
        & (xy[:, 1] > 7)
        & (xy[:, 1] < 1076)
    )
    ok &= ~((xy[:, 0] < 574) & (xy[:, 1] < 130))
    return n, d, ok


def register(frame, p, xy, rim, initial, prior):
    pose = initial.copy()
    pts = np.vstack([p, rim])
    for radius in (26, 17, 12, 8):
        q, j = cv.projectPoints(pts, pose[:3], pose[3:], K, None)
        jac = j[:, :6].reshape(-1, 2, 6)
        n, d, valid = edge(frame, rim, pose, radius)
        dj = np.sum(jac[len(p) :] * n[:, :, None], axis=1)
        error = xy - q[: len(p), 0]
        w = (1.0 + np.sum(error * error, axis=1) / 24.0) ** -1
        w[p[:, 1] < -0.1] *= 2.2
        weights = np.r_[np.repeat(w, 2), valid * 0.19 / (1.0 + (d / 5.0) ** 2)]
        J = np.vstack([jac[: len(p)].reshape(-1, 6), dj])
        B = J.T * weights
        penalty = np.array([80.0, 80.0, 65.0, 720.0, 720.0, 370.0]) ** 2
        diff = np.r_[error.ravel(), d]
        delta = np.linalg.solve(
            B @ J + np.diag(penalty), B @ diff + (prior - pose) * penalty
        )
        pose += delta
    return pose


def trim(frame, ref, guess):
    # The first screw is visible for virtually the whole approach. Match
    # directly at native resolution, independent of flow on the curved bow.
    scores = []
    for j in range(2):
        u, v = np.rint(anchors[j, :2]).astype(int)
        x, y = np.rint(guess[j]).astype(int)
        if y < -50:
            continue
        x0 = max(0, x - 91)
        y0 = max(0, y - 75)
        roi = frame[y0 : y + 76, x0 : x + 92]
        if min(roi.shape) < 40:
            continue
        patch = ref[v - 18 : v + 19, u - 18 : u + 19]
        ncc = cv.matchTemplate(roi, patch, cv.TM_CCOEFF_NORMED)
        _, score, _, (x1, y1) = cv.minMaxLoc(ncc)

        def delta(dx, dy, x1=x1, y1=y1, ncc=ncc, score=score):
            if x1 <= 0 or y1 <= 0 or x1 >= ncc.shape[1] - 1 or y1 >= ncc.shape[0] - 1:
                return 0.0
            a, b = ncc[y1 - dy, x1 - dx], ncc[y1 + dy, x1 + dx]
            return 0.5 * (b - a) / max(0.0001, 2 * score - a - b)

        if score > 0.58:
            scores.append((j, [x0 + x1 + 18 + delta(1, 0), y0 + y1 + 18 + delta(0, 1)]))
    return scores


def track(folder):
    frames = luma(folder)
    pts = unproject(anchors)
    uv = anchors[:, :2]
    result = np.zeros((N, 6))
    obs = np.full((N, len(uv), 2), np.nan)
    obs[base] = uv
    ref = frames[base]
    rim = contour()
    for sign in (-1, 1):
        for i in range(base + sign, N if sign > 0 else -1, sign):
            prev = i - sign
            st = result[prev].copy()
            if abs(prev - base) > 0:
                st += 0.63 * (st - result[prev - sign])
            guess = projected(pts, st)
            xy, ok = matches(frames[i], ref, uv, guess)
            ok &= np.linalg.norm(xy - guess, axis=1) < 44.0
            screws = trim(frames[i], ref, guess)
            if screws:
                offset = np.median([pos - guess[j] for j, pos in screws], axis=0)
                st[:2] += np.array([-offset[1], offset[0]]) / K[0, 0]
                for j, pos in screws:
                    xy[j] = pos
                    ok[j] = True
            state = register(frames[i], pts[ok], xy[ok], rim, st, st)
            xy, ok = matches(frames[i], ref, uv, projected(pts, state))
            err = np.linalg.norm(xy - projected(pts, state), axis=1)
            ok &= err < 12.0
            for j, pos in screws:
                xy[j] = pos
                ok[j] = True
            obs[i, ok] = xy[ok]
            result[i] = register(frames[i], pts[ok], xy[ok], rim, state, st)
            if i % 90 == 0:
                print(
                    i,
                    ok.sum(),
                    round(np.nanmedian(err[ok]), 1) if ok.any() else "-",
                    result[i].round(3),
                )
    if not np.all(np.isfinite(result)) or np.abs(result[:, 3:]).max() > 0.09:
        raise ValueError("Cabin registration lost")
    np.savez(Path(folder) / "head.npz", head=result, obs=obs)


def sensor_position(t, equisolid=False):
    """Scan coordinates in focal lengths. Preserve the original pose fit by default."""
    radius2 = np.sum(t * t, axis=-1, keepdims=True)
    if equisolid:
        secant = np.sqrt(1 + radius2)
        return t * np.sqrt(2 / (secant * (secant + 1)))
    return t / np.sqrt(1 + (2 / 3) * radius2)


def rolling_offset(uv, equisolid=False):
    """Residual motion after reading a rectified sensor (see glasses.comp).

    The leading axis is time. A point may be a whole row of correspondences.
    The gradient is the median across 930 frames of the independent rotor fit.
    """
    t = (uv - K[:2, 2]) / K.diagonal()[:2]
    xy = sensor_position(t, equisolid)
    seconds = -0.01281 * xy[..., :1]
    displacement = seconds * 30 * np.diff(uv, axis=0, prepend=uv[:1])
    return displacement / np.sqrt(1 + np.sum(displacement**2, axis=-1, keepdims=True) / 25)


def check(folder, other, head=None, rolling=False):
    # The third screw is above the image at t=131 and excluded from tracking.
    # Estimate its 3D location on every 26th sighting in the 720-line copy.
    # Score the other sightings without using them to update any camera pose.
    from scipy.optimize import least_squares

    h = np.load(Path(folder) / "head.npz")["head"] if head is None else head
    data = np.loadtxt(other, delimiter=",")
    selected = np.flatnonzero(np.isfinite(data[:, 7]))
    train = np.arange(len(selected)) % 26 == 0

    def error(p):
        x = R.from_rotvec(h[:, :3]).apply(unproject([p])[0]) + h[:, 3:]
        uv = image(x)
        if rolling:
            uv += rolling_offset(uv)
        return uv[selected] - 1.5 * data[selected, 7:9]

    sol = least_squares(
        lambda p: error(p)[train].ravel(), [1227.0, 0.0, 0.525], loss="soft_l1"
    )
    d = np.linalg.norm(error(sol.x)[~train], axis=1)
    print(
        "Third fastener",
        sol.x,
        "held-out observations",
        len(d),
        "median/p90/p99 px",
        np.percentile(d, [50, 90, 99]),
    )


if __name__ == "__main__":
    import sys

    track(sys.argv[1])
    if len(sys.argv) > 2:
        check(sys.argv[1], sys.argv[2])
