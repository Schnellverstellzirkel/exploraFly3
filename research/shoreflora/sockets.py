"""Audit vegetation sockets independently of draw order and projected size."""

import argparse
from pathlib import Path

import numpy as np
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree


def plants(path):
    raw = Path(path).read_bytes()
    if len(raw) < 64:
        raise ValueError(f"{path}: missing indirect header")
    header = np.frombuffer(raw, "<u4", 16)
    stones, shrubs = int(header[1]), int(header[10])
    if len(raw) != 64 + 32 * (stones + shrubs) or header[6] != stones + shrubs:
        raise ValueError(f"{path}: invalid instance counts")
    return np.frombuffer(raw, "<f4", offset=64 + 32 * stones).reshape(shrubs, 8)


def axes(look):
    yaw, pit, bank = np.radians(look[3:6])
    x = np.array([np.cos(yaw), -np.sin(yaw), 0])
    forward = np.cross([0, 0, 1], x) * np.cos(pit) + np.array([0, 0, np.sin(pit)])
    right = x * np.cos(bank) - np.cross(x, forward) * np.sin(bank)
    return right, forward, np.cross(right, forward)


def contact(samples, look, surface, stride):
    right, forward, up = axes(look)
    w, h = int(look[9]), int(look[12])
    focal = 0.5 * h / np.tan(np.deg2rad(look[8]) * 0.5)
    field = np.memmap(surface, dtype="<f4", mode="r").reshape(h // stride, w // stride, 32)
    row = plants(samples)
    row = row[(row[:, 3] > 0.025) & (row[:, :3] @ forward > 0)]
    xyz = row[:, :3]
    screen = np.c_[xyz @ right, -xyz @ up] * (focal / (xyz @ forward))[:, None] + [w / 2, h / 2]
    xy = (screen - (stride // 2 + 0.5)) / stride
    valid = np.all(xy >= 0.0, axis=1) & np.all(xy < [w // stride - 1, h // stride - 1], axis=1)
    xy, row, xyz = xy[valid], row[valid], xyz[valid]
    rays = map_coordinates(field[..., 7], xy.T[::-1], order=1)
    distance = np.linalg.norm(xyz, axis=1)
    normal = row[:, 5:6].copy().view("i1")[:, :3].astype(float)
    normal /= np.maximum(1.0, np.linalg.norm(normal, axis=1, keepdims=True))
    incidence = -np.sum(normal * xyz, axis=1) / distance
    # Positive means hovering. A hidden point can lie behind another ridge.
    delta = (rays - distance) * incidence
    face = field[np.rint(xy[:, 1]).astype(int), np.rint(xy[:, 0]).astype(int)]
    test = (incidence > 0.2) & np.isfinite(delta) & (rays > 0)
    visible = test & (abs(delta) < np.maximum(0.15, row[:, 3] * 0.35))
    print(
        "In frame",
        len(xyz),
        "front-facing",
        test.sum(),
        "deeply occluded",
        np.sum(test & ~visible & (delta < 0)),
        "well above",
        np.sum(test & ~visible & (delta > 0)),
    )
    if not visible.any():
        return
    print(
        "Surface p01/05/50/95/99 in mm",
        np.percentile(delta[visible] * 1000, [1, 5, 50, 95, 99]).round(2),
    )
    print(
        "Cover, bare roots, folded fraction",
        np.round(
            [
                face[visible, 23].mean(),
                (face[visible, 23] < 0.05).mean(),
                (face[visible, 19] > 0.0).mean(),
            ],
            4,
        ),
    )


def motion(samples, look, frames, travel):
    right, _, _ = axes(look)
    last = None
    distances = []
    unmatched, changes = 0, np.zeros(3, dtype=int)
    for i in range(frames):
        source = plants(f"{samples}-f{i}")
        xyz = source[:, :3].astype(float)
        q = (xyz[:, :2] ** 2).sum(1)
        radius = 6371000.0
        xyz[:, 2] += q / (radius + np.sqrt(radius**2 - q))
        xyz += travel * (i / frames - 0.5) * right
        tags = source[:, 4:].copy().view("u1")
        if last is not None:
            # Atomics may put a shrub at any address. Only compare reciprocal
            # nearest neighbours over two consecutive views, within 2 cm.
            prev, old = last
            if len(xyz) and len(prev):
                d, j = cKDTree(prev).query(xyz)
                _, k = cKDTree(xyz).query(prev)
                common = (d < 0.02) & (k[j] == np.arange(len(xyz)))
                a, b = tags[common], old[j[common]]
                distances.extend(d[common])
                unmatched += len(xyz) - len(a)
                changes += [
                    np.count_nonzero((a[:, 8] ^ b[:, 8]) & 15),
                    np.count_nonzero(np.any(a[:, 4:7] != b[:, 4:7], axis=1)),
                    np.count_nonzero(a[:, 14] != b[:, 14]),
                ]
            else:
                unmatched += len(xyz)
        last = (xyz, tags)
    print(
        "Pairs",
        len(distances),
        "unmatched arrivals",
        unmatched,
        "variant/normal/mass changes",
        changes,
    )
    if distances:
        print("Drift p50/95/99/max in mm", np.percentile(distances, [50, 95, 99, 100]) * 1000)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", help="SHORE_SAMPLES binary path")
    parser.add_argument(
        "--look", nargs=13, type=float, required=True, help="color-probe --look arguments"
    )
    parser.add_argument("--surface", help="Static --support --terrain binary")
    parser.add_argument("--stride", type=int, default=2)
    parser.add_argument("--frames", type=int, default=0)
    parser.add_argument("--travel", type=float, default=0.0)
    args = parser.parse_args()
    if not args.surface and args.frames < 2 or args.stride < 1:
        parser.error("Choose --surface or --frames >= 2. Stride must be positive.")
    if args.surface and args.travel:
        parser.error("Use a separate static capture for --surface.")
    if args.surface:
        contact(args.samples, args.look, args.surface, args.stride)
    if args.frames:
        motion(args.samples, args.look, args.frames, args.travel)


if __name__ == "__main__":
    main()
