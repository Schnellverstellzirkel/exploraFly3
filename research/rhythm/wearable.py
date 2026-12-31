"""Measure the live rig, a cached Grumman track and optional native 1080p exports."""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.signal import butter, sosfiltfilt
from scipy.ndimage import gaussian_filter1d

from glances import estimate

cv.setNumThreads(1)


def report(name, pose):
    def high(frequency):
        f = butter(3, frequency, btype="high", fs=30, output="sos")
        v = sosfiltfilt(f, pose, axis=0)[15:-15]
        return np.sqrt(np.mean(v**2, axis=0))

    print(name, *(high(k).round(3) for k in (1, 2, 5)))


def reference(path):
    screws = np.loadtxt(path / "track-118.csv", delimiter=",")
    for start, end in [(118, 131.8), (137.4, 149)]:
        a = screws[(screws[:, 0] >= round(30 * start)) & (screws[:, 0] < round(30 * end))]
        report(f"Grumman {start}", np.c_[0.5 * (a[:, 1:3] + a[:, 4:6]), a[:, 10:12]])
    rows = np.loadtxt(path / "panel.csv", delimiter=",").reshape((-1, 10, 5))
    valid = rows[:, :, 4].min(axis=0) >= 0.8
    report("Grumman panel", rows[:, valid, 2:4].mean(axis=1))


def rendered(path, scan, panel=False):
    # Use local panel detail in a hold. For a scan retain the whole image.
    # Fit rotation at the measured frame centre and the default 124° FOV.
    clip = cv.VideoCapture(str(path), cv.CAP_FFMPEG, [cv.CAP_PROP_N_THREADS, 1])
    if not clip.isOpened() or clip.get(cv.CAP_PROP_FPS) != 30:
        raise ValueError(f"Expected 30 Hz clip at {path}")
    before = None
    tracks, count = [], []
    while True:
        valid, frame = clip.read()
        if not valid:
            break
        if frame.shape[:2] != (1080, 1920):
            raise ValueError("Expected 1920 × 1080")
        gray = cv.cvtColor(frame, cv.COLOR_BGR2GRAY)
        y = 410 if panel else 610
        current = gray if scan else gray[y:y + 252, 830:1130]
        if before is not None:
            p = cv.goodFeaturesToTrack(before, 400, 0.003, 9)
            if p is None or len(p) < 8:
                raise ValueError(f"Too few features in {path} at frame {len(tracks)}")
            opt = dict(winSize=(25, 25), maxLevel=4 if scan else 1)
            q, ok, e = cv.calcOpticalFlowPyrLK(before, current, p, None, **opt)
            r, back, eb = cv.calcOpticalFlowPyrLK(current, before, q, None, **opt)
            keep = ((ok * back).ravel() > 0) & (np.sum((p - r) ** 2, axis=2).ravel() < 1)
            keep &= (e.ravel() < 16) & (eb.ravel() < 16)
            count.append(keep.sum())
            a, b = p[keep, 0], q[keep, 0]
            if scan:
                xy = np.c_[a, b] - [320, 180, 320, 180]
                tracks.append(estimate(xy, 960 / np.tan(np.deg2rad(62)))[:3])
            else:
                tracks.append(np.median(b - a, axis=0))
        before = current
    clip.release()
    step = np.asarray(tracks)
    if not count or min(count) < 8 or not np.isfinite(step).all():
        raise ValueError("Insufficient flow")
    print(path, "pairs", len(step), "min tracks", min(count))
    if scan:
        speed = np.linalg.norm(gaussian_filter1d(step[:, :2], 0.75, axis=0), axis=1)
        print("peak deg/s", round(30 * max(speed), 1), "sum", step.sum(axis=0).round(1))
    else:
        report("Panel px", np.cumsum(np.vstack(([0, 0], step)), axis=0))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tables", type=Path, nargs="*")
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--hold", type=Path, action="append", default=[])
    parser.add_argument("--panel", type=Path, action="append", default=[])
    parser.add_argument("--scan", type=Path, action="append", default=[])
    args = parser.parse_args()
    print("RMS above 1, 2 and 5 Hz [landmark x y, skyline y and roll]")
    if args.reference:
        reference(args.reference)
    for path in args.tables:
        print(path)
        data = np.loadtxt(path)
        for i, name in enumerate(("level", "loaded", "panel", "route", "wide")):
            x = data[data[:, 0] == i]
            report(name, x[x[:, 1] % 8 == 0, 2:])
    for path in args.hold:
        rendered(path, False)
    for path in args.panel:
        rendered(path, False, True)
    for path in args.scan:
        rendered(path, True)
