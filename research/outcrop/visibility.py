#!/usr/bin/env python3
"""Compare GPU cliff visibility to fixed CPU ray queries, without changing the game."""

import argparse
from pathlib import Path

import numpy as np

PATHS = ("strafe", "tilt", "arc", "scan", "jitter", "telephoto", "zoom", "turn", "dive")


def projection(table, filename, width):
    """Compare only fragments that reached the same physical receiver."""
    if width <= 0:
        raise ValueError("A positive --width is required for a frame")
    image = np.memmap(filename, dtype="<f4", mode="r").reshape(-1, width, 32)
    col, row = table[:, :2].astype(int).T
    if np.any(col < 0) or np.any(row < 0):
        raise ValueError("Negative receiver coordinates")
    q = image[row, col].astype(np.float64)
    # A house, a tree or a nearer projection may own the depth in the
    # final scene. Even a small offset can change which side of a crease
    # the receiver occupies. Require the terrain classification too.
    terrain = (q[:, 15] == 1) & (q[:, 27] < 0.0015)
    same = terrain & (np.abs(q[:, 7] - table[:, 2]) <= 0.02)
    strong = same & (q[:, 18] > 0.90)
    print(f"Matched {same.sum()}/{len(q)} original stations within 2 cm")
    for title, mask in (("matched", same), ("host>90%", strong)):
        if not mask.any():
            if title == "matched":
                raise ValueError("No matching terrain receivers")
            continue
        direct = q[mask, 16]
        if not np.all((direct >= -1e-5) & (direct <= 1.00001)):
            raise ValueError("Invalid visible fraction in --visibility capture")
        groups(title, direct, table[mask, -1] < 0)


def groups(name, light, clear):
    error = np.abs(light - clear)
    print(f"{name:<10} MAE {error.mean():.3%} on {len(light)} samples", end="")
    for label, selection in (("blocked", ~clear), ("clear", clear)):
        if selection.any():
            part = light[selection]
            print(
                f"   {label} {len(part)}   lost {1.0 - part.mean():.2%}   "
                f"under half {(part < 0.5).mean():.2%}",
                end="",
            )
    print()


def replay(table, filename):
    # The probe follows fixed (possibly hidden) receivers, eliminating
    # coverage changes and disocclusion from the temporal measurement.
    a = np.memmap(filename, dtype="<f4", mode="r").reshape(len(PATHS), -1, len(table), 2)
    if a.shape[1] < 2:
        raise ValueError("Need at least two frames per path")
    print(f"{len(table)} receivers, {a.shape[1]} frames per path")
    print("path          maximum   p99   steps over .15    crossings of .50    mean change")
    for tag, block in zip(PATHS, a):
        light, radius = block.transpose(2, 0, 1)
        if not np.all((light >= -1e-5) & (light <= 1.00001) & np.isfinite(radius)):
            raise ValueError("Invalid visibility or radius")
        inside = radius < 1.0
        both = inside[1:] & inside[:-1]
        if not both.any():
            print(f"{tag:<10} no consecutive samples")
            continue
        delta = np.abs(np.diff(light, axis=0))[both]
        flips = np.diff(light < 0.5, axis=0)[both].mean()
        print(
            f"{tag:<10} {delta.max():9.5f} {np.percentile(delta, 99):.5f}"
            f" {np.mean(delta > 0.15):15.5%} {flips:19.5%} {delta.mean():14.7f}"
        )
        truth = np.broadcast_to(table[:, -1] < 0, light.shape)
        groups(" " * 10, light[inside], truth[inside])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rays", type=Path, help="cliff-rays CSV")
    parser.add_argument("--frame", type=Path, help="color-probe --visibility, stride one")
    parser.add_argument("--width", type=int, default=0, help="width of the frame in pixels")
    parser.add_argument("--sequence", type=Path, help="ridge-pass binary field samples")
    args = parser.parse_args()
    if not (args.frame or args.sequence):
        parser.error("Provide a frame or sequence to compare")
    table = np.loadtxt(args.rays, delimiter=",", skiprows=1, ndmin=2)
    if table.shape[1] != 11 or not np.isfinite(table).all():
        parser.error("Need 11 finite fields per ray")
    if args.frame:
        projection(table, args.frame, args.width)
    if args.sequence:
        replay(table, args.sequence)


if __name__ == "__main__":
    main()
