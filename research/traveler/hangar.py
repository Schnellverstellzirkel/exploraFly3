"""Refine the stepped industrial hangar in the final Kerrville survey."""

import argparse
import struct
import subprocess
from pathlib import Path

import numpy as np
from regrowth import roofs, trees, unpack, update_exposure
from returns import SOUTH, WEST
from stand import write_crowns


def rebuild(previous):
    # Three gables and the two single planes sharing the long, offset
    # rear ridge. Eaves are relative to the terrain at each section centre.
    sections = np.array(
        [
            [232.52588, 961.50114, 42.87, 31.00, -2.41571, 6.16685, 1.250, 0.78, 0],
            [266.22714, 1001.87410, 61.48, 15.59, -2.41571, 5.94068, -1.295, 0.90, 0],
            [273.17372, 994.04715, 61.48, 5.34, 0.72588, 6.75223, -0.445, 0.89, 1],
            [247.27870, 937.86591, 24.28, 33.98, 2.29667, 4.30074, 1.439, 0.80, 3],
            [207.27372, 943.44809, 19.29, 13.64, -2.41571, 2.45475, 3.265, 0.55, 1],
        ],
        dtype="<f4",
    )
    updated = previous.copy()
    for row, original in zip(sections[:2], [(240.12, 951.96, 51.86), (266.68, 998.90, 62.69)]):
        idx = np.flatnonzero(np.max(np.abs(previous[:, :3] - original), axis=1) < 1.0)
        if len(idx) != 1:
            raise ValueError("Check gable outlines against the source survey")
        updated[idx] = row
    return np.vstack([updated, sections[2:]]), sections


def clear(crowns, sections):
    # Apply the same wall clearance used in the original stand fit.
    xy = crowns[:, [1, 0]] + [WEST, SOUTH]
    keep = np.ones(len(crowns), dtype=bool)
    for x, y, a, b, theta, *_ in sections:
        c, s = np.cos(theta), np.sin(theta)
        uv = (xy - [x, y]) @ np.array([[c, -s], [s, c]])
        outside = np.maximum(0.0, np.abs(uv) - [a / 2, b / 2])
        keep &= np.linalg.norm(outside, axis=1) > 0.55 + 1.5 * crowns[:, 3]
    return crowns[keep]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Survey after regrowth")
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    if args.source.resolve() == args.out.resolve():
        parser.error("Use a separate output directory")
    props = "kerrville.props.zst"
    stand = "kerrville.stand.zst"
    terrain = "kerrville.ground.zst"

    original = roofs(args.source / props)
    previous = trees(args.source / stand)
    updated, sections = rebuild(original)
    kept = clear(previous, sections)
    ground = update_exposure(
        unpack(args.source / terrain), (previous, original), (kept, updated), (48, 768, 384)
    )
    source = unpack(args.source / props)
    magic, count, fences = struct.unpack_from("<8sII", source)
    barriers = source[16 + count * 36 :]
    if len(barriers) != 20 * fences:
        raise ValueError("Truncated barriers")
    data = struct.pack("<8sII", magic, len(updated), fences) + updated.tobytes() + barriers

    args.out.mkdir(parents=True, exist_ok=True)
    write_crowns(args.out / stand, kept)
    for path, raw, level in [(props, data, "-16"), (terrain, ground, "-14")]:
        result = subprocess.run(
            ["zstd", "-q", level, "-c", f"--stream-size={len(raw)}"],
            input=raw,
            stdout=subprocess.PIPE,
            check=True,
        )
        (args.out / path).write_bytes(result.stdout)
    print(f"{len(updated)} roof sections, {len(previous) - len(kept)} conflicts cleared")


if __name__ == "__main__":
    main()
