"""Relative phasing of yaw and pitch along a window-to-panel transition."""

import argparse
import io
import subprocess
from pathlib import Path

import numpy as np
from glances import turns
from scipy.ndimage import gaussian_filter1d


def half(values):
    direction = np.sign(values[-1])
    path = values * direction
    target = path[-1] * 0.5
    i = np.argmax(path >= target)
    if i == 0:
        return 0.0
    return i - 1 + (target - path[i - 1]) / (path[i] - path[i - 1])


def describe(name, speed, rate):
    path = np.cumsum(speed, axis=0) / rate
    x, y, r = path[-1, :3]
    normal = np.array([-y, x]) / np.hypot(x, y)
    bend = np.ptp(path[:, :2] @ normal)
    lag = (half(path[:, 1]) - half(path[:, 0])) * 1000 / rate
    print(f"{name:10s} {x:5.1f} {y:5.1f} {r:5.1f}   {bend:4.1f}   {lag:5.0f}")


def simulate(direct):
    cmd = ["build/pursuit"]
    if direct:
        cmd.append("direct")
    table = np.loadtxt(io.BytesIO(subprocess.check_output(cmd)))
    name = "direct" if direct else "wear"
    for case in range(13, 16):
        rows = table[table[:, 0] == case]
        t = rows[:, 1]
        angles = rows[:, 8:11]
        _, pitch, roll = np.deg2rad(angles.T)
        # Resolve the angular vector along the current camera axes
        # and reverse the bank to get the corresponding image rotation.
        y, z, s = np.gradient(angles, t, axis=0).T
        local = np.c_[
            y * np.cos(pitch) * np.cos(roll) - z * np.sin(roll),
            z * np.cos(roll) + y * np.cos(pitch) * np.sin(roll),
            -s + y * np.sin(pitch),
        ]
        speed = np.linalg.norm(gaussian_filter1d(local, 6, axis=0)[:, :2], axis=1)
        first, last = np.flatnonzero(speed > 0.07 * speed.max())[[0, -1]]
        describe(f"{name} {case}", local[first : last + 1], 240)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--flow", type=Path, help="Glasses flow cache, as in GLANCES.md")
    args = parser.parse_args()
    print("case         yaw pitch  roll  bend  lag-ms")
    if args.flow:
        v = 30.0 * turns(
            np.concatenate([np.load(x) for x in sorted(args.flow.glob("flow-*.npy"))[:3]])
        )
        for a, b in [(59.22, 60.40), (70.77, 71.72), (72.60, 73.81)]:
            describe(f"{a:.2f}", v[round(30 * a) : round(30 * b)], 30)
    simulate(True)
    simulate(False)
