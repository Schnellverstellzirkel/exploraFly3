#!/usr/bin/env python3
"""Compare exported water runs with independent NVE surveyed lake polygons."""

from pathlib import Path
import argparse
import json

import numpy as np

CENTRES = {"olden": (379200, 6845000), "fjord": (397000, 6879200)}


def survey(path, region):
    src = json.loads(path.read_text())
    if src["spatialReference"]["wkid"] != 25832 or src.get("exceededTransferLimit"):
        raise ValueError("Expected complete ETRS89 UTM 32N NVE lake polygons")
    mask = np.zeros((4096, 4096), dtype=np.int32)
    for f in src["features"]:
        rings = [np.array(p) for p in f["geometry"]["rings"]]
        a = (np.vstack([p[:-1] for p in rings]) - CENTRES[region]) / 10 + 2048
        b = (np.vstack([p[1:] for p in rings]) - CENTRES[region]) / 10 + 2048
        if np.any(a.max(axis=0) < 0) or np.any(a.min(axis=0) >= 4096):
            continue
        low = max(int(np.ceil(a[:, 1].min())), 0)
        high = min(int(np.ceil(a[:, 1].max())), 4096)
        for y in range(low, high):
            crossing = (a[:, 1] > y) != (b[:, 1] > y)
            p, q = a[crossing], b[crossing]
            x = p[:, 0] + (q[:, 0] - p[:, 0]) * (y - p[:, 1]) / (q[:, 1] - p[:, 1])
            for i, j in np.clip(np.ceil(np.sort(x)).astype(int), 0, 4096).reshape(-1, 2):
                mask[y, i:j] = f["attributes"]["vatnlnr"]
    return mask


def basin_runs(path):
    wet = np.zeros((4096, 4096), dtype=np.int32)
    for i, y, left, right in np.loadtxt(path, dtype=int, usecols=range(4), ndmin=2):
        wet[y, left:right] = i
    return wet


def summary(path, wet, ids):
    mapped = ids > 0
    count = np.bincount(wet.ravel())
    hits = np.bincount(wet[mapped], minlength=len(count))
    use = (wet > 0)
    print(path, "components", len(count)-1,
          "majority overlap", np.count_nonzero(hits[1:] * 2 >= count[1:]),
          "mapped posts", np.count_nonzero(use & mapped),
          "unmapped posts", np.count_nonzero(use & ~mapped))
    return use


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("region", choices=CENTRES)
    parser.add_argument("runs", type=Path, nargs="+")
    parser.add_argument("--survey", type=Path, default=Path(".cache/geology/NVE-shapes.json"))
    args = parser.parse_args()
    ids = survey(args.survey, args.region)
    masks = [summary(path, basin_runs(path), ids) for path in args.runs]
    ref = np.bincount(ids[masks[0]])
    for path, mask in zip(args.runs[1:], masks[1:]):
        new = np.bincount(ids[mask], minlength=len(ref))
        loss = ref - new[:len(ref)]
        losses = np.flatnonzero(loss > 16)
        print(path, "lake ID / measured posts lost / baseline",
              [(int(i), int(loss[i]), int(ref[i])) for i in losses if i > 0])


if __name__ == "__main__":
    main()
