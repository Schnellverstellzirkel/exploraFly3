"""Measure the 1080p F4 signal on a tracked approach without registering images.

Run from the root as python3 -m research.optics.delivery. Inputs stay local.
The motion sample starts at video second 131, game second 13.
"""
import argparse
import json
from pathlib import Path
import subprocess

import cv2 as cv
import numpy as np

from research.traveler import compare

BURST = 18
Y709 = np.array([[.2126, .7152, .0722]], np.float32)


def check_size(path):
    probe = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
        "stream=width,height,avg_frame_rate", "-of", "json", str(path)])
    info = json.loads(probe)["streams"][0]
    if (info["width"], info["height"], info["avg_frame_rate"]) != (1920, 1080, "30/1"):
        raise ValueError(f"{path} must be 1920x1080 at 30 Hz")


def decode(path, start, count, source=False):
    # The reference is limited range Y'CbCr 709. Specify its matrix, as the
    # conversion to RGB can otherwise default to 601. The game movie is FFV1.
    command = ["ffmpeg", "-v", "error", "-ss", str(start), "-threads", "2",
               "-i", str(path), "-an", "-frames:v", str(count)]
    if source:
        command += ["-vf", "scale=in_color_matrix=bt709:out_range=full"]
    command += ["-pix_fmt", "rgb24", "-threads", "2", "-f", "rawvideo", "-"]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        for i in range(count):
            frame = process.stdout.read(1920 * 1080 * 3)
            if len(frame) != 1920 * 1080 * 3:
                raise ValueError(f"{path} ended before frame {i}")
            yield np.frombuffer(frame, np.uint8).reshape((1080, 1920, 3))
        if process.wait():
            raise ValueError(f"Decode failed for {path}")


def profile(rgb):
    # Adapt edge_response.py's vertical seal scans to include R'-Y' and B'-Y'.
    region = rgb[:585, 615:1416]
    y = cv.transform(region, Y709)
    x = np.arange(y.shape[1])
    transition = 23 + np.diff(y, axis=0)[23:-23].argmax(axis=0)
    line = region[transition[:, None] + np.arange(-21, 22), x[:, None]]
    level = cv.transform(line, Y709)
    lo = np.median(level[:, :9], axis=1)
    hi = np.median(level[:, -9:], axis=1)
    keep = (hi - lo > 70) & (lo < 112) & (hi > 138)
    keep &= np.ptp(level[:, :9], axis=1) < 26
    keep &= np.ptp(level[:, -9:], axis=1) < 26
    luminance = level[keep]
    normalized = (luminance - lo[keep, None]) / (hi - lo)[keep, None]
    return np.stack((normalized, line[keep, :, 0] - luminance,
                     line[keep, :, 2] - luminance), axis=-1)


def width(v):
    start, end = np.median(v[:8]), np.median(v[-8:])
    # Take the first crossing on a profile with overshoot.
    step = np.maximum.accumulate((v - start) / (end - start))
    a, b = np.interp([.10, .90], step, np.arange(len(step)))
    return b - a


def high_pass(v):
    return (v - cv.GaussianBlur(v, (0, 0), sigmaX=1)).std()


def measure(frames):
    profiles, levels, texture, errors, rim = [], [], [], [], []
    previous = None
    for index, frame, reference in frames:
        rgb = frame.astype(np.float32)
        target = reference.astype(np.float32)
        mask = compare.support(index)
        profiles.append(profile(rgb))
        y = cv.transform(rgb, Y709)
        sample = y[::3, ::3][mask[::3, ::3] > 0]
        levels.append([*np.percentile(sample, [1, 50, 99]), 100 * np.mean(sample >= 240)])
        difference = cv.transform(rgb - target, Y709)
        error = np.mean(cv.mean(cv.absdiff(rgb, target), mask)[:3])
        change = cv.mean(np.abs(difference - previous), mask)[0] if previous is not None else 0
        previous = difference
        errors.append((error, change))
        # Fixed crops for sky, grass, panel and dial during the short moving shot.
        rim.append(np.percentile(y[61:288, 1663:1720], 99))
        bands = []
        for x, z, w, h in [(1249, 225, 309, 93), (1515, 595, 202, 158),
                           (1159, 982, 189, 56), (1726, 124, 147, 159)]:
            v = y[z:z+h, x:x+w]
            bands.append(high_pass(v))
        texture.append(bands)
    lines = np.concatenate(profiles)
    y, r, b = np.median(lines, axis=0).T
    print(f"  {len(lines)} scans  rise {100*np.diff(y).max():.2f}%  "
          f"overshoot {100*(y[21:28].max()-1):.2f}%  "
          f"10–90 widths Y / R−Y / B−Y {width(y):.2f} {width(r):.2f} {width(b):.2f} px")
    print("  Y p1/50/99 and % ≥240", np.mean(levels, axis=0).round(2),
          f" RGB MAE {np.mean(errors, axis=0)[0]:.3f}")
    if len(errors) == BURST:
        print("  high-pass SD sky/turf/coaming/dial", np.median(texture, axis=0).round(2),
              f" temporal Y MAE {np.mean(errors[1:], axis=0)[1]:.3f}"
              f" rim p99 {np.median(rim):.2f}")


def flight(movie):
    """Check a different camera and lighting without a matched reference."""
    check_size(movie)
    rows = []
    for frame in decode(movie, 0, 12):
        y = cv.transform(frame.astype(np.float32), Y709)
        dial = y[710:875, 865:1090]
        peak = y[320:494, 250:522]
        rows.append([np.median(dial), 100*np.mean(dial < 3), high_pass(dial),
                     high_pass(peak), 100*np.mean(y > 250), 100*np.mean(y >= 254.99)])
    print(movie)
    print("  dial Y and % <3, dial and peak high-pass, full % >250 and white",
          np.median(rows, axis=0).round(3))


def pairs(samples, game=None):
    if game is None:
        for index, frame in samples:
            yield index, frame, frame
    else:
        for (index, ref), frame in zip(samples, game, strict=True):
            yield index, frame, ref


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, nargs="?")
    parser.add_argument("--motion", type=Path, nargs="+")
    parser.add_argument("--stills", type=Path, nargs="+")
    parser.add_argument("--flight", type=Path, nargs="+")
    args = parser.parse_args()
    cv.setNumThreads(1)
    if args.motion or args.stills:
        if not args.reference:
            parser.error("the Kerrville tests require a reference movie")
        check_size(args.reference)
    elif not args.flight:
        parser.error("provide --motion, --stills or --flight")
    if args.flight:
        for movie in args.flight:
            flight(movie)
    if args.motion:
        sample = list(enumerate(decode(args.reference, 131, BURST, True), 390))
        print("Motion, reference")
        measure(pairs(sample))
        for movie in args.motion:
            print(movie)
            check_size(movie)
            measure(pairs(sample, decode(movie, 0, BURST)))
    if args.stills:
        for label, times in (("Fit", compare.FIT), ("Check", compare.CHECK)):
            sample = [((t-118)*30, frame) for t in times
                      for frame in decode(args.reference, t, 1, True)]
            print(label, "reference")
            measure(pairs(sample))
            for folder in args.stills:
                print(folder)
                game = (bgr[:, :, ::-1] for bgr in compare.stills(folder, times))
                measure(pairs(sample, game))


if __name__ == "__main__":
    main()
