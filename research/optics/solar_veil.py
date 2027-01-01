"""Measure stray light on the native Kerrville recording. No image alignment."""

import argparse
import subprocess
import warnings
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.optimize import least_squares, nnls
from scipy.spatial.transform import Rotation

from research.traveler import compare

FIT = (868, 869)
DIRECT = range(867, 873)
QUIET = (856, 857, 858, 860, 882, 884, 885, 886)
BURST = range(861, 883)
LUMA = np.array([[.0722, .7152, .2126]], np.float32)
CENTRE = np.array([960, 540])
FOCAL = 1575.


def lamp():
    pose = np.fromfile("assets/kerrville.track", "<f4").reshape(compare.FRAMES, 16)
    view = Rotation.from_euler("ZXY", pose[:, 3:6] * [-1, 1, 1])
    x, y, z = view.inv().apply([-.34, .90, .39]).T
    return np.column_stack((x / y, -z / y))


def film(path, offset):
    cmd = ["ffmpeg", "-v", "error", "-ss", str(offset + QUIET[0] / 30), "-threads", "2",
           "-i", str(path), "-an", "-frames:v", str(QUIET[-1] - QUIET[0] + 1),
           "-pix_fmt", "bgr24", "-f", "rawvideo", "-"]
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as process:
        for i in range(QUIET[0], QUIET[-1] + 1):
            raw = process.stdout.read(1920 * 1080 * 3)
            if len(raw) != 1920 * 1080 * 3:
                raise ValueError(f"Short input in {path} at {i}")
            yield np.frombuffer(raw, np.uint8).reshape((1080, 1920, 3))
        if process.wait():
            raise ValueError(f"Cannot decode {path}")


def opaque(label):
    return ((label == 6) | (label == 7) | (label == 8)).astype("u1")


def measure(source, path, start, labels):
    axis = CENTRE + FOCAL * lamp()
    support = compare.support(135)
    rows = np.arange(1080, dtype="f") + .5
    cols = np.arange(1920, dtype="f") + .5
    history = None
    summary = {}
    for i, a, b in zip(range(QUIET[0], QUIET[-1] + 1), film(source, 118), film(path, -start),
                       strict=True):
        if i not in BURST:
            continue
        label = cv.resize(labels[i], (1920, 1080), interpolation=cv.INTER_NEAREST)
        near = np.hypot((cols - axis[i, 0])[None, :], (rows - axis[i, 1])[:, None])
        clean = cv.erode(opaque(label), np.ones((25, 25), "u1"))
        masks = {"frame": support, "shell": clean * (near < 460), "far": clean * (near >= 460),
                 "port": ((label == 19) & (near < 250)).astype("u1")}
        masks = {key: cv.bitwise_and(mask, support) for key, mask in masks.items()}
        rgb = cv.absdiff(a, b)
        y = cv.transform(cv.subtract(b, a, dtype=cv.CV_32F), LUMA)
        if history is not None:
            dy = cv.absdiff(y, history[0])
        for key, mask in masks.items():
            n = cv.countNonZero(mask)
            mae = sum(cv.mean(rgb, mask)[:3]) / 3
            signed = cv.mean(y, mask)[0]
            count, changes = 0, 0.
            if history is not None:
                both = cv.bitwise_and(mask, history[1][key])
                count = cv.countNonZero(both)
                changes = count * cv.mean(dy, both)[0]
            for group in ("burst", "direct" if i in DIRECT else "covered",
                          "fit" if i in FIT else "check" if i in DIRECT else None):
                if group is not None:
                    total = summary.setdefault((group, key), np.zeros(5))
                    total += [n, n * mae, n * signed, count, changes]
        history = y, masks
    print(path)
    for (group, zone), (n, mae, bias, pairs, delta) in summary.items():
        print(f"{group:7} {zone:6}  {n:9.0f} px  RGB {mae/n:6.3f}  "
              f"Y signed {bias/n:+6.3f}  change {delta/pairs:6.3f}")


def linear(rgb):
    # Approximate inverse for fitting lobe locations on broad midtones only.
    code = np.clip(rgb / 255., 0., .97)
    v = np.where(code < .04045, code / 12.92, ((code + .055) / 1.055)**2.4)
    base = np.sqrt(.25 * .0335**2 + .253 * v / (1. - v)) - .5 * .0335
    z = base.copy()
    for _ in range(5):
        z = base / (1. + .014 / (z * z + .0001))**.35
    return z


def fit(source, control, start, labels):
    grid = np.stack(np.meshgrid(np.arange(4, 1920, 8), np.arange(4, 1080, 8)), axis=-1)
    u, v = grid.transpose(2, 0, 1)
    support = (compare.support(135)[4::8, 4::8] > 0) & (u > 50) & (u < 1200) & (v < 830)
    vignette = 1. - .04 * np.sum(((grid - CENTRE) / CENTRE)**2, axis=-1, keepdims=True)
    axis = lamp()
    quiet, fit_frames = [], []
    for i, a, b in zip(range(QUIET[0], QUIET[-1] + 1), film(source, 118), film(control, -start),
                       strict=True):
        if i not in QUIET and i not in FIT:
            continue
        mask = support & (cv.erode(opaque(labels[i, ::2, ::2]), np.ones((4, 4), "u1")) > 0)
        pa, pb = [linear(cv.resize(img, (240, 135), interpolation=cv.INTER_AREA)[:, :, ::-1])
                  for img in (a, b)]
        d = (pa - pb) / vignette
        if i in QUIET:
            quiet.append(np.where(mask[..., None], d, np.nan))
        else:
            fit_frames.append((mask, i, d))
    with warnings.catch_warnings():
        warnings.filterwarnings("ignore", message="All-NaN slice")
        static = np.nan_to_num(np.nanmedian(quiet, axis=0)).clip(-.025, .025)
    position = np.vstack([(grid[m] - CENTRE) / FOCAL for m, _, _ in fit_frames])
    sun = np.vstack([np.tile(axis[i], (np.count_nonzero(m), 1)) for m, i, _ in fit_frames])
    target = np.vstack([(d - static)[m] for m, _, d in fit_frames])

    def objective(t, report=False):
        broad, narrow, k, sigma, j, sx, sy, angle = t

        def density(xy, w):
            return np.exp(-.5 * np.sum((xy / w)**2, axis=1)) / (2 * np.pi * np.prod(w))

        c, s = np.cos(angle), np.sin(angle)
        rotated = (position - j * sun) @ np.array([[c, -s], [s, c]])
        basis = np.column_stack([density(position - sun, (broad, broad)),
                                 density(position - sun, (narrow, narrow)),
                                 density(position - k * sun, (sigma, sigma)),
                                 density(rotated, (sx, sy))])
        amp = np.linalg.lstsq(basis, target, rcond=None)[0]
        for _ in range(3):
            weight = (1 + ((basis @ amp - target) / .023)**2)**(-.25)
            amp = np.column_stack([nnls(basis * w[:, None], y * w)[0]
                                   for w, y in zip(weight.T, target.T)])
        if report:
            print("Broad/narrow widths, first scale/width, second scale/widths/angle", t.round(4))
            print("Integrated exposed RGB", amp.round(6), sep="\n")
            for n in range(-1, 4):
                reduced = amp.copy()
                if n >= 0:
                    reduced[n] = 0.
                print(f"Omit {n:2d}  mean absolute residual {np.abs(basis @ reduced - target).mean():.6f}")
        return np.arcsinh((basis @ amp - target) / .024).ravel()

    initial = [.166, .052, .7, .04, .75, .015, .14, .12]
    low = [.1, .015, .45, .012, .50, .006, .07, -.50]
    high = [.24, .099, .96, .08, .91, .045, .30, .50]
    result = least_squares(objective, initial, bounds=(low, high), max_nfev=100)
    objective(result.x, report=True)


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("labels", type=Path, help="survey-gaps output, fixed for all builds")
    parser.add_argument("game", type=Path, nargs="+", help="30 Hz native exports")
    parser.add_argument("--start", type=float, default=28, help="Game time of first frame")
    parser.add_argument("--fit", action="store_true", help="Estimate lobes with the first control")
    args = parser.parse_args()
    labels = np.memmap(args.labels, "u1", "r", shape=(compare.FRAMES, 270, 480))
    if args.fit:
        fit(args.source, args.game[0], args.start, labels)
    for game in args.game:
        measure(args.source, game, args.start, labels)
