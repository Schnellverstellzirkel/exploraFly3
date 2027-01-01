"""Measure signed chroma excursions in delivered 1080p30 landing movies.

Use the 4:2:0 samples directly. A sample covers its 2 by 2 luma cell.
Positive means bluer or redder than interpolation between the two
plateaus by the local luma. These are image statistics on moving edges.
They cannot separate glass, optics, sensor and distribution effects.
"""
import argparse
import json
from pathlib import Path
import subprocess

import cv2 as cv
import numpy as np

from research.optics import delivery
from research.traveler import compare


def frames(path, start, count, size=None):
    """Keep the original sampling lattice, including portrait pilot films."""
    if size is None:
        delivery.check_size(path)
        size = (1920, 1080)
    probe = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
        "stream=width,height,pix_fmt,color_range,color_space", "-of", "json", str(path)])
    info = json.loads(probe)["streams"][0]
    width, height = size
    if (info["width"], info["height"]) != size or width % 2 or height % 2:
        raise ValueError(f"{path} must have even dimensions {width}x{height}")
    actual = tuple(info.get(key) for key in ("pix_fmt", "color_range", "color_space"))
    if actual != ("yuv420p", "tv", "bt709"):
        raise ValueError(f"{path} must use limited range BT.709 4:2:0")
    command = ["ffmpeg", "-v", "error", "-ss", str(start), "-threads", "1",
               "-i", str(path), "-an", "-frames:v", str(count), "-threads", "1",
               "-pix_fmt", "yuv420p", "-f", "rawvideo", "-"]
    pixels = width * height
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        for i in range(count):
            data = process.stdout.read(3 * pixels // 2)
            if len(data) != 3 * pixels // 2:
                raise ValueError(f"{path} ended before frame {i}")
            y, u, v = np.split(np.frombuffer(data, np.uint8), [pixels, 5 * pixels // 4])
            yield (y.reshape(height, width), u.reshape(height // 2, width // 2),
                   v.reshape(height // 2, width // 2))
        if process.wait():
            raise ValueError(f"Decode failed for {path}")


def scans(frame, mask, index, vertical):
    y, u, v = frame
    luminance = y.T if vertical else y
    # Cycle the phase through all 15 rows or columns over half a second.
    first = 3 + (index * 4) % 15
    step = np.diff(luminance[first::15].astype(np.float32), axis=1)
    strength = np.abs(step)
    peaks = (strength >= 14) & (strength == cv.dilate(strength, np.ones((1, 25), np.uint8)))
    i, j = np.nonzero(peaks[:, 22:-22])
    j += 22
    direction = np.sign(step[i, j]).astype(int)
    # Scan from dark to bright with the largest step between samples 21 and 22.
    row = first + i * 15
    col = j + (direction < 0)
    line = col[:, None] + direction[:, None] * np.arange(-21, 23)
    x, z = (row[:, None], line) if vertical else (line, row[:, None])
    profile = y[z, x]
    lo = np.median(profile[:, :8], axis=1)
    hi = np.median(profile[:, -8:], axis=1)
    keep = (hi - lo > 60) & (lo < 120) & (hi > 126) & np.all(mask[z, x] > 0, axis=1)
    keep &= (np.ptp(profile[:, :8], axis=1) < 23) & (np.ptp(profile[:, -8:], axis=1) < 23)
    px, py = (row, col) if vertical else (col, row)
    locations = np.c_[np.full(len(row), index), px, py, direction * (2 if vertical else 1)]
    return np.c_[locations, profile, u[z//2, x//2], v[z//2, x//2]][keep].astype(np.int16)


def measure(lines):
    channels = lines[:, 4:].reshape(-1, 3, 44).astype(np.float32)
    lo = np.median(channels[:, :, :8], axis=2, keepdims=True)
    hi = np.median(channels[:, :, -8:], axis=2, keepdims=True)
    luma = (channels[:, 0] - lo[:, 0]) / (hi[:, 0] - lo[:, 0])
    residual = channels - lo - np.clip(luma[:, None, :], 0, 1) * (hi - lo)
    # Convert studio Cb/Cr differences to B'-Y' and R'-Y' in 8-bit RGB units.
    excess = residual[:, 1:, 17:26].mean(axis=2) * [1.8556, 1.5748] * (255/224)
    blue, red = np.median(excess, axis=0)
    width = delivery.width(np.median(luma, axis=0))
    return f"{len(lines):6d}  {width:5.2f}  {blue:+6.2f}  {red:+6.2f}"


def report(path, start, count, pan=False):
    print(f"{path} from {start} s   count  width    ΔB-Y    ΔR-Y")
    # Retain identical conservative exclusions on the unpaired glance.
    masks = [compare.support(135), compare.support(0)]
    samples = []
    for i, frame in enumerate(frames(path, start, count)):
        for vertical in [False, True]:
            samples.append(scans(frame, masks[i < 135], i, vertical))
    data = np.concatenate(samples)
    t, x, y, direction = data[:, :4].T
    # Half-width units, same metric along x and y.
    rx, ry = (x - 960)/960, (y - 540)/960
    radius = np.hypot(rx, ry)
    radial = np.sign(direction) * np.where(abs(direction) == 1, rx, ry)
    for lower, upper in [(0, .6), (.6, .95), (.95, 1.15)]:
        zone = (radius >= lower) & (radius < upper)
        for label, side in [("in", -radial), ("out", radial)]:
            selected = data[zone & (side > .65 * radius)]
            if len(selected):
                print(f"  r {lower:.2f}–{upper:.2f} {label:3s}   {measure(selected)}")
    if pan:
        return

    lo = np.median(data[:, 4:12], axis=1)
    hi = np.median(data[:, 40:48], axis=1)
    rim = (y > 92) & (y < 420)
    regions = {
        "seal": (x > 620) & (x < 1420) & (y < 445) & (direction == 2) & (lo < 84) & (hi > 157),
        "post": (x > 50) & (x < 610) & (y > 350) & (y < 840) & (direction == 1) & (lo < 64) & (hi > 140),
        "rim in": rim & (x > 1560) & (direction == -1) & (lo < 96) & (hi > 144),
        "rim out": rim & (x > 1590) & (direction == 1) & (hi > 157),
    }
    # First 18 frames after each existing approach check time.
    check = np.isin(118 + t//30, compare.CHECK) & (t % 30 < delivery.BURST)
    for region, selected in regions.items():
        for label, chosen in [("all", selected), ("check", selected & check)]:
            if chosen.any():
                print(f"  {region:7s} {label:5s}      {measure(data[chosen])}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("films", type=Path, nargs="*")
    parser.add_argument("--pan", action="store_true", help="also check a separate moving glance")
    args = parser.parse_args()
    cv.setNumThreads(1)
    report(args.reference, 118, compare.FRAMES)
    if args.pan:
        report(args.reference, 51, 570, pan=True)
    for film in args.films:
        report(film, 0, compare.FRAMES)
