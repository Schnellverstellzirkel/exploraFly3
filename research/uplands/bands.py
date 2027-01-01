"""Measure registered detail in a native crop or a short same-camera move.

Usage
    bands.py x y w h one.jpg
    bands.py x y w h 0.png 8.png 16.png 24.png
    bands.py x y w h reference.webm
The movie case reads frames 0, 2, 4 and 6. Use a 30 Hz source to match
the 1/15 second spacing of every eighth frame in the renderer probe.
"""

from pathlib import Path
import sys

import cv2
import numpy as np


def read(paths):
    if len(paths) == 1 and Path(paths[0]).suffix.lower() in {".webm", ".mp4"}:
        stream = cv2.VideoCapture(paths[0])
        print("fps", stream.get(cv2.CAP_PROP_FPS))
        for index in range(7):
            ok, frame = stream.read()
            if not ok:
                raise ValueError(f"Short video at frame {index}")
            if not index % 2:
                yield frame
        return
    for path in paths:
        frame = cv2.imread(path)
        if frame is None:
            raise ValueError(f"Missing image {path}")
        yield frame


def spatial(frame, patch):
    b, g, r = cv2.split(frame[patch].astype(np.float32))
    y = cv2.cvtColor(frame[patch], cv2.COLOR_BGR2GRAY).astype(np.float32)
    smooth = [cv2.GaussianBlur(y, (0, 0), sigma) for sigma in (0.84, 1.68, 3.36)]
    bands = [(y - smooth[0]).std()] + [
        (u - v).std() * np.sqrt(2) for u, v in zip(smooth, smooth[1:])
    ]
    # A hue proxy only, sensitive to mineral colour and exposure as well.
    warm = np.mean(((g - r) < -5) & ((g - b) < 25))
    hann = np.outer(np.hanning(y.shape[0]), np.hanning(y.shape[1]))
    power = np.abs(np.fft.rfft2((y - smooth[2]) * hann)) ** 2
    fy = np.fft.fftfreq(y.shape[0])[:, None]
    fx = np.fft.rfftfreq(y.shape[1])[None, :]
    radius = np.hypot(fx, fy)
    bins = power[(radius >= 0.10) & (radius < 0.45)]
    top = max(1, round(0.001 * len(bins)))
    concentration = np.partition(bins, -top)[-top:].sum() / max(1e-12, bins.sum())
    return np.array([r.mean(), g.mean(), b.mean(), 100 * warm, *bands, 100 * concentration])


def temporal(first, second, x, y, w, h):
    # Track the same sites in both directions. Use the complete frames
    # for the flow solve so the edge of the crop can move out of it.
    a, b = [cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY) for frame in (first, second)]
    points = np.mgrid[x : x + w : 6, y : y + h : 6].reshape(2, -1).T
    p = np.ascontiguousarray(points, dtype=np.float32)
    args = dict(winSize=(19, 19), maxLevel=3, minEigThreshold=0.0001)
    q, ok, _ = cv2.calcOpticalFlowPyrLK(a, b, p, None, **args)
    back, valid, _ = cv2.calcOpticalFlowPyrLK(b, a, q, None, **args)
    stable = np.linalg.norm(back - p, axis=1) < 0.65
    inside = (q >= 1).all(axis=1) & (q < np.array(b.shape[::-1]) - 2).all(axis=1)
    keep = stable & inside & ok[:, 0].astype(bool) & valid[:, 0].astype(bool)
    if not keep.any():
        return np.array([0, np.nan, np.nan])
    ref = a[points[:, 1], points[:, 0]].astype(float)
    warped = cv2.remap(b, q[:, None, :], None, cv2.INTER_LINEAR).ravel()
    residual = np.sqrt(np.mean((ref[keep] - warped[keep]) ** 2))
    displacement = np.linalg.norm(q[keep] - p[keep], axis=1)
    return np.array([100 * keep.mean(), np.median(displacement), residual])


def measure(paths, x, y, w, h):
    frames = list(read(paths))
    if not all(x >= 0 and y >= 0 and x + w <= f.shape[1] and y + h <= f.shape[0] for f in frames):
        raise ValueError("Crop outside frames")
    patch = np.s_[y : y + h, x : x + w]
    stats = np.vstack([spatial(frame, patch) for frame in frames])
    print("RGB warm% RMS1 RMS2 RMS4 top0.1%", stats[0].round(2))
    if len(frames) > 1:
        motion = np.vstack([
            temporal(a, b, x, y, w, h) for a, b in zip(frames, frames[1:])
        ])
        print("mean", stats.mean(axis=0).round(2), "range", np.ptp(stats, axis=0).round(2))
        print("tracked% median-pixels RMS", motion.mean(axis=0).round(2))


if __name__ == "__main__":
    cv2.setNumThreads(1)
    measure(sys.argv[5:], *map(int, sys.argv[1:5]))
