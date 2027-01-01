"""Static-ground feature tracks across the native glasses sequence, offline only."""

import argparse
import csv
from pathlib import Path

import cabin
import cv2 as cv
import numpy as np
import skytrack

# The delivered clip contains titles on the upper left and lower edges.
# Keep the original pixel convention even when caching only the ground.
CROP = 180


class Frames:
    def __init__(self, path):
        self.data = np.memmap(path, "u1", "r", shape=(cabin.N, 1080 - CROP, 1920))

    def __getitem__(self, index):
        if not isinstance(index, tuple):
            return np.pad(self.data[index], ((CROP, 0), (0, 0)))
        frames, rows, columns = index
        if isinstance(rows, slice):
            return self[frames][rows, columns]
        return self.data[frames, np.maximum(0, rows - CROP), columns]


def window(frame, seed, mask):
    # A track end must clear the full projected interior, the moving
    # blades and video titles. Work on the 8 px mask for feature seeding.
    x, y = np.meshgrid(np.arange(240) * 8 + 3.5, np.arange(135) * 8 + 3.5)
    pts = np.column_stack((x.ravel(), y.ravel()))
    a = skytrack.clear(seed, pts).reshape(mask.shape) & (mask == 0)
    a &= (x > 40) & (x < 1880) & (y >= CROP + 20) & (y < 1056)
    a &= ~(((x < 830) & (y > 831) & (frame < 515)) | ((x > 1420) & (y > 955)))
    a &= (
        y
        - (
            539.5
            + (1575 * np.tan(seed[4]) - np.sin(seed[5]) * (x - 959.5)) / np.cos(seed[5])
        )
        > -110
    )
    return a


def flow(frames, seed, mask):
    rotations = skytrack.view(seed[:, :6])
    opt = {
        "winSize": (23, 19),
        "maxLevel": 2,
        "criteria": (3, 14, 0.01),
        "flags": cv.OPTFLOW_USE_INITIAL_FLOW,
    }
    pts = np.empty((0, 2), "f")
    ids = np.empty(0, int)
    count = 0
    rows = []
    offset = np.float32([0, CROP])
    for i, current in enumerate(frames.data):
        open_area = window(i, seed[i], mask[i])
        if i and len(pts):
            previous = frames.data[i - 1]
            # Predict orientation and a rough surface intersection. Lucas–
            # Kanade remains free to follow more distant elevated objects.
            rays = skytrack.rays(pts) @ rotations[i - 1].T
            plane = np.interp(seed[i, 1], [0, 600], [0, 2.57])
            distance = np.clip(
                (seed[i, 2] - plane) / np.maximum(0.001, -rays[:, 2]), 5, 8000
            )
            r = rays + (seed[i - 1, :3] - seed[i, :3]) / distance[:, None]
            predict = skytrack.image(r @ rotations[i]).astype("f")
            start = pts - offset
            end, ok, err = cv.calcOpticalFlowPyrLK(
                previous, current, start, (predict - offset).copy(), **opt
            )
            back, good, _ = cv.calcOpticalFlowPyrLK(
                current, previous, end, start.copy(), **opt
            )
            sym = np.linalg.norm(back - start, axis=1)
            err = err.ravel()
            x, y = ((end + offset + 0.5) / 8).astype(int).T
            take = (
                (ok * good).ravel().astype(bool)
                & (sym < 0.53)
                & (err < 9.0)
                & (x > 0)
                & (x < 240)
                & (y > 0)
                & (y < 135)
                & open_area[y.clip(0, 134), x.clip(0, 239)]
            )
            pts = end[take] + offset
            ids = ids[take]
            rows.append(
                np.column_stack((ids, np.full(len(pts), i), pts, err[take], sym[take]))
            )
        if i % 3 == 0:
            # Thin in image space before detection so repeated edges
            # never dominate the small number of skyline observations.
            valid = cv.resize(
                open_area.astype("u1"), (1920, 1080), interpolation=cv.INTER_NEAREST
            )
            for x, y in np.rint(pts).astype(int):
                cv.circle(valid, (x, y), 19, 0, -1)
            extra = cv.goodFeaturesToTrack(
                current,
                max(10, 340 - len(pts)),
                0.0016,
                20,
                mask=valid[CROP:],
                blockSize=9,
            )
            if extra is not None:
                new = extra.reshape(-1, 2) + offset
                keys = np.arange(count, count + len(new))
                count += len(new)
                rows.append(
                    np.column_stack(
                        (keys, np.full(len(keys), i), new, np.zeros((len(keys), 2)))
                    )
                )
                pts = np.concatenate((pts, new))
                ids = np.concatenate((ids, keys))
    obs = np.concatenate(rows)
    obs = obs[np.bincount(obs[:, 0].astype(int))[obs[:, 0].astype(int)] >= 6]
    return obs[np.argsort(obs[:, 0], kind="stable")]


def landmarks(paths):
    for path in paths:
        with path.open(newline="") as stream:
            for row in csv.DictReader(stream):
                yield (
                    int(row["frame"]),
                    *[
                        float(row[k])
                        for k in (
                            "world_x",
                            "world_y",
                            "world_z",
                            "observed_u",
                            "observed_v",
                        )
                    ],
                )


def reserve(obs, paths):
    # Exclude complete tracks if they ever approach a landmark reserved
    # for the independent check. Interpolate the excluded region between
    # consecutive observations, including missed frames.
    reject = np.zeros(len(obs), bool)
    for path in paths:
        data = np.asarray(list(landmarks([path])))
        frames = np.unique(data[:, 0])
        boxes = []
        for f in frames:
            p = data[data[:, 0] == f, 4:]
            boxes.append([*p.min(0), *p.max(0)])
        lo, top, hi, bottom = [
            np.interp(obs[:, 1], frames, a) for a in np.array(boxes).T
        ]
        x, y = obs[:, 2:4].T
        reject |= (
            (obs[:, 1] >= frames[0] - 15)
            & (obs[:, 1] <= frames[-1] + 15)
            & (x > lo - 58)
            & (x < hi + 58)
            & (y > top - 48)
            & (y < bottom + 48)
        )
    return obs[~np.isin(obs[:, 0], obs[reject, 0])]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("luma", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("seed", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--sky", action="store_true")
    args = parser.parse_args()
    frames = Frames(args.luma)
    seed = skytrack.read(args.seed)
    mask = skytrack.exclusion(args.mask)
    if args.sky:
        for gap in (1, 4, 19, 37, 29, 7, 13):
            pairs = skytrack.correspondences(frames, seed, mask, gap)
            print(gap, len(pairs), flush=True)
            skytrack.report(seed[:, :6], pairs)
            np.save(args.output / f"sky{gap}.npy", pairs)
    else:
        samples = flow(frames, seed, mask)
        count = np.unique(samples[:, 0], return_counts=True)[1]
        print(len(count), "tracks", len(samples), "points")
        print("lifetimes", np.percentile(count, [10, 50, 90, 99, 100]))
        np.save(args.output / "observations.npy", samples)
