"""Measure the 30 Hz approach at native pixel coordinates, without registration."""
import argparse
import json
from pathlib import Path
import subprocess

import cv2 as cv
import numpy as np


# Seconds in the reference. Fit photometry on the first group only.
FIT = (118, 124, 131, 134, 137, 142)
CHECK = (126, 127, 129, 133, 135, 136, 138, 148)
WIDTH, HEIGHT, FRAMES = 1920, 1080, 930


def support(frame):
    # Only the three publisher graphics, padded to the neighbouring 8x8 blocks.
    mask = np.full((HEIGHT, WIDTH), 255, np.uint8)
    mask[48:128, 56:568] = 0
    mask[976:1040, 1464:1864] = 0
    if frame < 135:
        mask[856:1032, 56:808] = 0
    return mask


def film(path, start):
    query = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
        "stream=width,height,avg_frame_rate", "-of", "json", str(path)])
    info = json.loads(query)["streams"][0]
    if (info["width"], info["height"], info["avg_frame_rate"]) != (WIDTH, HEIGHT, "30/1"):
        raise ValueError(f"{path} must be 1920x1080 at 30 Hz")
    cmd = ["ffmpeg", "-v", "error", "-ss", str(start), "-threads", "2",
           "-i", str(path), "-an", "-frames:v", str(FRAMES), "-pix_fmt", "bgr24",
           "-f", "rawvideo", "-"]
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as proc:
        for index in range(FRAMES):
            raw = proc.stdout.read(HEIGHT * WIDTH * 3)
            if len(raw) != HEIGHT * WIDTH * 3:
                raise ValueError(f"{path} ended before frame {index}")
            yield np.frombuffer(raw, np.uint8).reshape((HEIGHT, WIDTH, 3))
        if proc.wait():
            raise ValueError(f"Cannot decode {path}")


def stills(path, times):
    for second in times:
        frame = cv.imread(str(path / f"f{second}.png"))
        if frame is None or frame.shape != (HEIGHT, WIDTH, 3):
            raise ValueError(f"Expected a native still at {second} in {path}")
        yield frame


def measure(indices, reference, rendered):
    # Accumulate raw counts, so the first frames with a larger caption carry
    # only as much weight as the number of visible pixels justifies.
    hist = np.zeros(256, np.int64)
    error = squared = delta = comparisons = 0.
    previous = None
    luma = np.array([[.0722, .7152, .2126]], np.float32)
    supports = [support(135), support(0)]
    frames = 0
    for i, a, b in zip(indices, reference, rendered, strict=True):
        mask = supports[i < 135]
        diff = cv.absdiff(a, b)
        weight = cv.countNonZero(mask) / 3.
        error += sum(cv.mean(diff, mask)[:3]) * weight
        sq = cv.multiply(diff, diff, dtype=cv.CV_32F)
        squared += sum(cv.mean(sq, mask)[:3]) * weight
        blue, green, red = cv.split(diff)
        worst = cv.max(cv.max(blue, green), red)
        hist += cv.calcHist([worst], [0], mask, [256], [0, 256]).ravel().astype(np.int64)
        if len(indices) == FRAMES:
            # Compare changes in nonlinear 709 luma across consecutive frames.
            signed = cv.transform(cv.subtract(a, b, dtype=cv.CV_32F), luma)
            if previous is not None:
                both = cv.bitwise_and(previous[0], mask)
                n = cv.countNonZero(both)
                delta += n * cv.mean(cv.absdiff(signed, previous[1]), both)[0]
                comparisons += n
            previous = mask, signed
        frames += 1
    n = hist.sum()
    print(f"{frames:3d} frames  RGB MAE {error/n:6.3f}  PSNR {10*np.log10(255**2*n/max(squared,1e-20)):5.2f} dB"
          f"  exact {100*hist[0]/n:.5f}%  within 8 {100*hist[:9].sum()/n:.2f}%"
          f"  within 16 {100*hist[:17].sum()/n:.2f}%"
          + (f"  temporal Y MAE {delta/comparisons:.3f}" if comparisons else ""))


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="Local reference video, or folder of f118.png etc.")
    parser.add_argument("game", type=Path, help="31 s export, or corresponding folder of PNG captures")
    args = parser.parse_args()
    if args.game.is_dir():
        for label, times in (("Fit   ", FIT), ("Check ", CHECK)):
            print(label, end="")
            measure([(t - 118) * 30 for t in times], stills(args.reference, times), stills(args.game, times))
    else:
        measure(range(FRAMES), film(args.reference, 118), film(args.game, 0))
