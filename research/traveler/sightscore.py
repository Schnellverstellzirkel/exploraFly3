"""Measure the recorded runway and moving skyline against two real F4 exports."""

import argparse
import subprocess
from pathlib import Path

import cabin
import cv2 as cv
import numpy as np
import rollout
import sightlines
import skytrack
from contours import unmasked
from sightmarks import Airfield


def decode(video, skip=0):
    args = [
        "ffmpeg",
        "-v",
        "error",
        "-threads",
        "1",
        "-i",
        str(video),
        "-an",
        "-filter_threads",
        "1",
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
    with subprocess.Popen(args, stdout=subprocess.PIPE) as stream:
        while raw := stream.stdout.read(1920 * 1080):
            if skip:
                skip -= 1
            else:
                yield np.frombuffer(raw, "u1").reshape(1080, 1920)
        if stream.wait() or skip:
            raise ValueError(f"Unable to decode {video}")


def film(path):
    if path.is_file():
        yield from decode(path)
        return
    # Short jobs can share a GPU. All chunks after the first have
    # six frames of temporal pre-roll. Align by the simulation tick.
    for second in range(0, 31, 3):
        yield from decode(path / f"clip{second}.mp4", 6 if second else 0)


def skyline(image, rows):
    # Detect the edge independently in each film, at the same held-out
    # columns in the same 71-pixel search window. Use native luma.
    u = rows[:, 4].round().astype(int)
    v = (rows[:, 5] + rows[:, 8]).round().astype(int)
    t = np.arange(-35, 36)
    a = np.median([image[v[:, None] + t, u[:, None] + dx] for dx in (-2, 0, 2)], axis=0)
    high = a[:, :9].mean(axis=1)
    low = a[:, -9:].mean(axis=1)
    w = np.maximum(0, (a[:, :-4] - a[:, 4:]) * 0.6 + (a[:, 1:-3] - a[:, 3:-1]) * 0.4)
    val = w * np.clip((a[:, 2:-2] - high[:, None] + 32.0) / 15.0, 0.0, 1.0)
    idx = val.argmax(axis=1) + 2
    valid = (
        (high - low > 7.0)
        & (high > 156.0)
        & (low > 51)
        & (val.max(axis=1) > 4.0)
        & (abs(t[idx]) < 27)
    )
    w *= np.exp(-0.5 * ((t[2:-2] - t[idx, None]) / 3.2) ** 2)
    height = v + (w @ t[2:-2]) / (w.sum(axis=1) + 0.0001)
    return np.where(valid, height, np.nan)


def probes(track, ground, mask):
    # Work in precisely the same projected cross-sections in each export.
    # Sample the dashed axis every metre, staying clear of its ends.
    stations = []
    for a, b, l, r, u, v in ground.strokes:
        if 308.0 < a < 910.0 and b - a > 30.0 and r - l < 1:
            y = np.arange(a + 2.0, b - 2.0, 1.0)
            x = (l + r) * 0.5 + (u + v - l - r) * 0.5 * (y - a) / (b - a)
            stations.append(np.column_stack((x, y)))
    axis = ground.terrain(np.vstack(stations))
    q = track[:, :6]
    xy, depth = rollout.transform(q, axis)
    x, y = xy.transpose(2, 0, 1)
    ok = (
        (depth > 15.0)
        & (depth < 108.0)
        & (x > 215)
        & (x < 1680)
        & (y > 460)
        & (y < 1000)
    )
    k, j = np.where(ok)
    uv = xy[k, j]
    du = 1575.0 / depth[k, j]
    keep = []
    for i in np.unique(k):
        idx = k == i
        visible = np.ones(idx.sum(), bool)
        for shift in (-1.0, 0.0, 1.0):
            p = uv[idx] + du[idx, None] * [shift, 0.0]
            visible &= skytrack.exterior(mask[i], p) & skytrack.clear(track[i], p)
        keep.append(visible)
    return np.column_stack((k, uv, du))[np.concatenate(keep)]


def stripe(image, rows):
    # Compare horizontal centre of contrast in the same scanline.
    # Reject low contrast, occluded or implausibly narrow sections.
    x, y, scale = rows[:, 1:].T
    t = np.linspace(-1.25, 1.25, 101)
    u = x[:, None] + t * scale[:, None]
    p = cv.remap(
        image, np.float32(u), np.float32(y[:, None] * np.ones_like(t)), cv.INTER_LINEAR
    ).astype(float)
    outside = np.median(p[:, abs(t) > 0.99], axis=1)
    inside = np.median(p[:, abs(t) < 0.21], axis=1)
    peak = inside - outside
    w = np.clip((p - outside[:, None]) / np.maximum(peak[:, None], 3), 0.0, 1.0)
    coverage = w.sum(axis=1)
    offset = (w @ t) / np.maximum(0.1, coverage)
    valid = (
        (outside > 90.0)
        & (inside < 228.0)
        & (peak > 7.0)
        & (coverage > 15.0)
        & (coverage < 58.0)
    )
    return np.where(valid, offset * scale, np.nan)


def measure(seed, frames, mask, sites, path):
    rows = np.load(sites)["ridge"]
    rows = rows[rows[:, -1] == 1]
    # Score the same world strip projected by the seed in both renders.
    # Leave the actual rendered paints and geometry free to disagree.
    y = np.arange(0.0, 1265.0, 2.0)
    ground = Airfield()
    pos = ground.terrain(
        np.column_stack((np.repeat([-14.7, 14.7], len(y)), np.tile(y, 2)))
    )
    pixels, depth = rollout.transform(seed[:, :6], pos)
    left, right = np.split(pixels, 2, axis=1)
    raw = np.zeros((540, 960), "u1")
    probes_xy = probes(seed, ground, mask)
    sky, paint = [], []
    total = 0.0
    count = 0
    for i, rendered in zip(range(cabin.N), film(path), strict=True):
        source = frames[i]
        points = rows[rows[:, 0] == i]
        if len(points):
            error = skyline(rendered, points) - skyline(source, points)
            sky.append(np.column_stack((points[:, 0], error)))
        sections = probes_xy[probes_xy[:, 0] == i]
        if len(sections):
            offset = stripe(rendered, sections) - stripe(source, sections)
            paint.append(np.column_stack((sections[:, 0], offset)))
        raw[:] = 0
        visible = depth[i, : len(y)] > 10.0
        if visible.any():
            xy = np.vstack([left[i, visible], right[i, visible][::-1]])
            cv.fillPoly(raw, [np.rint(xy * 0.5).astype(np.int32)], 1)
        raw &= cv.resize(
            (mask[i] == 0).astype("u1"), (960, 540), interpolation=cv.INTER_NEAREST
        )
        yy, xx = np.nonzero(raw)
        pts = np.column_stack((xx * 2, yy * 2))
        keep = unmasked(i, pts) & skytrack.clear(seed[i], pts)
        col, row = pts[keep].T
        total += np.sum(abs(rendered[row, col].astype(float) - source[row, col]))
        count += len(row)
    print(path, count, "runway luma samples, absolute mean", round(total / count, 3))
    return np.vstack(sky), np.vstack(paint)


def report(samples, good, label):
    k, errors = samples[good].T
    # The per-frame signed median isolates coherent movement.
    # Require at least three mutually visible bearings for each endpoint.
    heights = np.full(cabin.N, np.nan)
    for i in np.flatnonzero(np.bincount(k.astype(int)) >= 3):
        heights[i] = np.median(errors[k == i])

    def stats(x):
        return np.nanpercentile(abs(x), [50, 90, 99]).round(3).tolist()

    print(len(k), label, "absolute p50, p90, p99", stats(errors))
    for gap in (1, 7, 13, 29, 60):
        drift = heights[gap:] - heights[:-gap]
        print("gap", gap, "frames,", np.isfinite(drift).sum(), "pairs", stats(drift))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("luma", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("seed", type=Path)
    parser.add_argument("sites", type=Path)
    parser.add_argument("exports", nargs="+", type=Path)
    args = parser.parse_args()
    seed = skytrack.read(args.seed)
    mask = skytrack.exclusion(args.mask)
    frames = sightlines.Frames(args.luma)
    records = [measure(seed, frames, mask, args.sites, p) for p in args.exports]
    for label, series in zip(
        ("skyline y", "centreline x"), zip(*records, strict=True), strict=True
    ):
        common = np.logical_and.reduce([np.isfinite(s[:, 1]) for s in series])
        for name, record in zip(args.exports, series, strict=True):
            print(name)
            report(record, common, label)
