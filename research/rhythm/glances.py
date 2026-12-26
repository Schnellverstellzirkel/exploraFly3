"""Measure apparent turn profiles on single continuous shots. No footage output."""

import itertools
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation


def rays(p, f):
    v = np.column_stack(((p - [640.0, 360.0]) / f, np.ones(len(p))))
    return v / np.linalg.norm(v, axis=1)[:, None]


def estimate(xy, f):
    # Fit the rotation that takes old image bearings to new bearings.
    if len(xy) < 8:
        return np.full(5, np.nan)
    a = rays(xy[:, :2], f)
    b = rays(xy[:, 2:], f)
    w = np.ones(len(a))
    for k in range(5):
        u, _, v = np.linalg.svd((b.T * w) @ a)
        q = u @ v
        if np.linalg.det(q) < 0:
            q = u @ np.diag([1.0, 1.0, -1.0]) @ v
        e = f * np.linalg.norm(a @ q.T - b, axis=1)
        w = 1 / (1 + (e / max(2.0, np.median(e))) ** 2)
    r = Rotation.from_matrix(q).as_rotvec(degrees=True)
    return np.array([-r[1], -r[0], r[2], np.median(e), len(xy)])


def turns(flow, f=1050):
    idx = flow[:, 0]
    b = np.searchsorted(idx, np.arange(1, 74 * 30 + 2))
    return np.array(
        [
            estimate(flow[i:j, 1:], f) if k >= 39 * 30 else np.full(5, np.nan)
            for k, (i, j) in enumerate(itertools.pairwise(b))
        ]
    )


def profile(a, start, end, rate=30):
    v = a[round(start * rate) : round(end * rate), :3]
    if not np.isfinite(v).all():
        print("check", start, np.where(~np.isfinite(v[:, 0]))[0])
        return
    run = np.r_[0, np.cumsum(np.linalg.norm(v[:, :2], axis=1))]
    i = np.interp(run[-1] * np.array([0.1, 0.5, 0.9]), run, np.arange(len(run))) / rate
    speed = np.linalg.norm(gaussian_filter1d(v[:, :2], 0.75, axis=0), axis=1) * rate
    print(
        f"{start:5.2f}-{end:5.2f}",
        "sum",
        v.sum(axis=0).round(1),
        f"arc {run[-1]:5.1f} peak {speed.max():6.1f} t10,50,90",
        i.round(3),
        f"span {i[-1] - i[0]:.3f} rMed {np.nanmedian(a[round(start * rate) : round(end * rate), 3]):.2f}",
    )


def mustang(path):
    # Central disc of the delivered 480 x 360 wide lens.
    # Measure screen travel, never assume the Grumman's focal length.
    import subprocess

    import cv2 as cv

    cv.setNumThreads(1)
    first, stop = 694 * 30, 708 * 30
    cmd = [
        "ffmpeg",
        "-v",
        "error",
        "-threads",
        "1",
        "-ss",
        str(first / 30),
        "-i",
        str(path),
        "-frames:v",
        str(stop - first),
        "-vf",
        "extractplanes=y",
        "-pix_fmt",
        "gray",
        "-threads",
        "1",
        "-f",
        "rawvideo",
        "-",
    ]
    params = {"winSize": (17, 17), "maxLevel": 3}
    samples = []
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as video:
        prev = None
        for i in range(first, stop):
            img = np.frombuffer(video.stdout.read(480 * 360), np.uint8).reshape(
                (360, 480)
            )
            if prev is not None:
                p = cv.goodFeaturesToTrack(prev, 450, 0.0025, 7).reshape((-1, 2))
                q, ok, err = cv.calcOpticalFlowPyrLK(prev, img, p, None, **params)
                r, back, errb = cv.calcOpticalFlowPyrLK(img, prev, q, None, **params)
                good = (
                    (ok * back).ravel().astype(bool)
                    & (np.sum((r - p) ** 2, axis=1) < 1.0)
                    & (err.ravel() < 18.0)
                    & (errb.ravel() < 18.0)
                )
                good &= np.linalg.norm((q + p) / 2 - [240.0, 180.0], axis=1) < 148.0
                if good.sum() < 10:
                    raise ValueError(f"not enough tracks at {i}")
                v = np.median(q[good] - p[good], axis=0)
                samples.append([*v, good.sum()])
            prev = img
        if video.wait():
            raise ValueError("Decoding failed")
    a = np.array(samples)
    print("min tracks", np.min(a[:, 2]))
    for start, end in (
        (695.1, 695.96),
        (695.96, 696.60),
        (700.0, 701.15),
        (703.78, 704.5),
        (704.51, 705.10),
    ):
        v = a[round(start * 30) - first : round(end * 30) - first, 0]
        path = np.r_[0, np.cumsum(abs(v))]
        i = (
            np.interp(path[-1] * np.array([0.1, 0.9]), path, np.arange(len(path)))
            / 30.0
        )
        print(
            start,
            end,
            "x widths",
            round(v.sum() / 480.0, 3),
            "t10-90",
            round(i[1] - i[0], 3),
            "peak widths/s",
            round(abs(gaussian_filter1d(v, 0.75)).max() * 30 / 480, 3),
        )


if __name__ == "__main__":
    import sys

    base = Path(".cache/rhythm/meta")
    flow = np.concatenate([np.load(f) for f in sorted(base.glob("flow-*.npy"))[:3]])
    if flow[-1, 0] < 74 * 30 - 1:
        raise RuntimeError("Run glasses.py flow up to frame 2220 first.")
    a = turns(flow)
    for start, end in (
        (41.43, 42.66),
        (46.73, 47.91),
        (51.62, 52.61),
        (52.90, 53.62),
        (53.60, 54.50),
        (55.53, 56.35),
        (56.35, 57.16),
        (57.20, 58.17),
        (58.17, 59.22),
        (59.22, 60.40),
        (60.40, 61.36),
        (68.73, 69.57),
        (69.73, 70.76),
        (70.77, 71.72),
        (71.72, 72.59),
        (72.60, 73.81),
    ):
        profile(a, start, end)
    if len(sys.argv) > 1:
        mustang(sys.argv[1])
