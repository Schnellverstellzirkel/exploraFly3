"""Estimate changes in exposure from native blade-edge widths.

Run with PYTHONPATH=. python3 research/traveler/blade_meter.py --help.
The control movie must use the old 310 microsecond shutter. Meter readings
come from traveler-timing running the same approach as the new movie.
"""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import rotor_scan as scan
from scipy.spatial.transform import Rotation

from research.optics.chromatic import frames
from research.traveler import compare


class Shaft(scan.Camera):
    def __init__(self, track, probe):
        # Obtain the actual shaft calibration used in the control run.
        # Convert the aircraft basis to the camera right/down/forward one.
        data = subprocess.check_output([probe]).splitlines()
        hub, axis, _, shape = [np.fromstring(line, sep=" ") for line in data[:4]]
        hub = hub[[0, 2, 1]] * [1, -1, 1]
        axis = axis[[0, 2, 1]] * [1, -1, 1]
        initial = scan.unit(scan.AXIS)
        tilt = axis[:2] * initial[2] / axis[2] - initial[:2]
        self.change = np.r_[hub - scan.HUB, tilt, 1000 * shape[7:9]]
        self.r = Rotation.from_rotvec(track[:, 6:9]).as_matrix()
        self.o = -np.einsum("nik,ni->nk", self.r, track[:, 9:12])

    def strips(self, track, labels):
        radii = np.r_[np.arange(0.26, 0.901, 0.016), 0.91, 0.915, 0.92, 0.925]
        uv, angle = self.roots(track, radii, self.change)
        t, j, b = np.where((abs(angle) < 1.9) & (uv[..., 1] > -20))
        q = uv[t, j, b]

        # Refine the linear seed on the curved readout surface. The same
        # gradient converts pixels to millimetres across the local chord.
        def offset(step):
            return self.residual(track, t, q + step, self.change, curved=True)[0]

        for _ in range(3):
            g = np.column_stack([offset(d) - offset(-d) for d in 0.5 * np.eye(2)])
            denom = np.maximum(0.05, np.sum(g * g, axis=1))
            q -= g * (offset(0) / denom)[:, None]

        x, y = q.astype(int).T
        keep = (x > 90) & (x < 1830) & (y > 60) & (y < 1035)
        ids = labels[t[keep], y[keep] // 4, x[keep] // 4]
        keep[keep] = np.isin(ids, [4, 5])  # blade or sweep, clear of cabin edges
        scale = np.linalg.norm(g, axis=1)
        normal = scan.unit(g)
        probes = (
            q[:, None]
            + np.array([-140, 0, 140])[:, None] * (normal / scale[:, None])[:, None]
        )
        for early, frame in [(False, 135), (True, 0)]:
            k = keep & ((t < 135) == early)
            x, y = probes[k].astype(int).transpose(2, 0, 1)
            mask = compare.support(frame)
            keep[k] = np.all(mask[y.clip(0, 1079), x.clip(0, 1919)] > 0, axis=1)
        x, y = self.hit(t, q, self.change)
        return scan.Strips(
            t[keep], q[keep], np.hypot(x, y)[keep], normal[keep], scale[keep]
        )


def measure(args):
    n = compare.FRAMES
    track = (
        np.fromfile("assets/kerrville.track", dtype="<f4").astype(float).reshape(n, 16)
    )
    labels = np.memmap(args.classes, "u1", "r", shape=(n, 270, 480))
    strips = Shaft(track, args.probe).strips(track, labels)
    t = strips.frame
    held = (t // 30) % 3 == 1

    def scan_movie(path, start):
        return scan.measure(strips, (y for y, _, _ in frames(path, start, n)))

    pilot = scan_movie(args.pilot, 118)
    control = scan_movie(args.control, 0)
    # Twice the 25-75% width approximates travel during the exposure.
    # Subtract the same measurement from the control on each strip.
    # Keep chords away from the spinner and the rounded tip.
    r = strips.radius
    ok = (pilot[3] > 0.3) & (control[3] > 0.3) & (r >= 0.415) & (r < 0.835)
    speed = track[t, 15] * r
    duration = 310 + 1000 * (pilot[2] - control[2]) / speed
    target = np.array(
        [np.median(duration[ok & (t // 30 == i)]) for i in range(n // 30)]
    )
    print("Exposure strips", ok.sum())
    print("Estimated microseconds", np.round(target, 1))
    readings = np.loadtxt(args.meter, skiprows=2)
    if not np.array_equal(readings[:, 0], np.arange(n)):
        raise ValueError("Expected complete meter output from frame zero")
    shutter = 1e6 * readings[:, 2].reshape(-1, 30).mean(axis=1)
    for name, gate in [
        ("all", np.arange(n // 30) >= 0),
        ("held", np.arange(n // 30) % 3 == 1),
    ]:
        y = target[gate]
        p = shutter[gate]
        print(
            f"{name} fixed MAE {abs(y - 310).mean():.2f} us, metered {abs(y - p).mean():.2f} us,"
            f" r {np.corrcoef(y, p)[0, 1]:.3f}"
        )
    for path in [args.control, *args.candidates]:
        result = control if path == args.control else scan_movie(path, 0)
        good = (pilot[3] > 0.3) & (result[3] > 0.3)
        print(path)
        for tag, gate in [("held", held), ("first 3s", t < 90), ("last 1s", t >= 900)]:
            k = gate & good
            centre, width, rise = [(result[i] - pilot[i])[k] for i in range(3)]
            print(
                f"{tag} {k.sum()} median centre {np.median(centre / strips.mm_per_pixel[k]):+.3f} px"
                f" chord {np.median(width):+.2f} mm, rise {np.median(rise):+.2f} mm"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pilot", type=Path)
    parser.add_argument("classes", type=Path)
    parser.add_argument("meter", type=Path)
    parser.add_argument("control", type=Path)
    parser.add_argument("candidates", type=Path, nargs="*")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    measure(parser.parse_args())
