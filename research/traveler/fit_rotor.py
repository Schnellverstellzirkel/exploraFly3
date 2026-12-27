"""Fit rotor phase, sensor scan, and the shaft geometry from the landing."""

import argparse
from pathlib import Path

import numpy as np
from cabin import luma
from fit_rig import physical
from rigsolve import eliminate
from rotor_scan import Camera, measure, sensor_position, shaft, strips, tips
from scipy import sparse


def motion_prior(start):
    # Regularize phase and scan corrections. Smooth the scan itself too,
    # retaining the large monotonic rotation in the unwrapped phase.
    n = len(start)
    a = sparse.csr_matrix((n * 3, n * 3))
    q = np.zeros(n * 3)
    for order, pen in enumerate(
        [(0.065, 0.135, 0.15), (0.05, 0.022, 0.021), (0.005, 0.015, 0.015)]
    ):
        stencil = np.diff(np.eye(1 + order), n=order, axis=0)[0]
        d = sparse.diags(stencil, range(order + 1), shape=(n - order, n))
        m = sparse.kron(d.T @ d, sparse.diags((3 / np.array(pen)) ** 2))
        a += m
        if order:
            reg = start.copy()
            if order == 1:
                reg[:, 0] = 0
            q -= m @ reg.ravel()
    return np.stack([np.pad(a.diagonal(-j), (0, j)) for j in range(7)]), q


def linearize(residual):
    target = residual(np.zeros(7))
    jac = np.column_stack([(target - residual(axis * 1.0e-6)) / 1.0e-6 for axis in np.eye(7)])
    return target, jac


def tip_residual(camera, ends, change):
    x, y = camera.hit(*ends, change)
    return 1000 * (np.hypot(x, y) - 0.926)


def fit(camera, seed, frame, observed, mass, ends=None, curved=False):
    n = len(seed)
    # First pass fixes the plane tightly until radial evidence is available.
    sigmas = np.array([0.0015, 0.002, 0.0012, 0.0027, 0.0027, 12.0, 25.0])
    if ends is None:
        sigmas[:] = 1.0e-5
    norm = np.diag((3.0 / sigmas) ** 2)
    target, jg = linearize(lambda z: camera.residual(seed, frame, observed, z, curved)[0])
    if ends is not None:
        length, tip_j = linearize(lambda z: tip_residual(camera, ends, z))
    _, radius = camera.residual(seed, frame, observed, np.zeros(7), curved)
    jt = (1000 * radius)[:, None] * np.column_stack(
        (np.ones(len(frame)), sensor_position(observed, curved))
    )
    diag, q = motion_prior(seed[:, 12:15])
    x, z = np.zeros_like(q), np.zeros(7)
    for it in range(10):
        residual = target - np.einsum("ni,ni->n", jt, x.reshape(n, 3)[frame]) - jg @ z
        weight = mass / (1 + (residual / max(3.35, 19.0 * 0.69**it)) ** 2)
        band = diag.copy()
        coupled = np.zeros((len(q), 8))
        coupled[:, 0] = q
        for j in range(3):
            b = weight * jt[:, j]
            coupled[j::3, 0] += np.bincount(frame, b * target, minlength=n)
            for k in range(j + 1):
                band[j - k, k::3] += np.bincount(frame, b * jt[:, k], minlength=n)
            for k in range(7):
                coupled[j::3, k + 1] = np.bincount(frame, b * jg[:, k], minlength=n)
        shape = norm + (jg.T * weight) @ jg
        rhs = jg.T @ (weight * target)
        if ends is not None:
            v = 4.0 / (1.0 + ((length - tip_j @ z) / 5.0) ** 2)
            shape += (tip_j.T * v) @ tip_j
            rhs += tip_j.T @ (v * length)
        x, z = eliminate(band, coupled, shape, rhs)
    track = seed.copy()
    track[:, 12:15] += x.reshape(n, 3)
    return track, z


def calibrate(camera, seed, frames, exclude=False):
    paths = strips(camera, seed)
    centers, width, rise, weight = measure(paths, frames)
    keep = weight > 0.25
    print(len(paths.frame), "strips,", keep.sum(), "high-confidence")
    for radius in (0.3, 0.51, 0.79, 0.86):
        near = keep & (abs(paths.radius - radius) < 0.035)
        print(
            f"At {radius} m, width {np.median(width[near]):.1f} mm, equivalent blur width {np.median(rise[near]):.1f} mm"
        )
    observed = paths.peak(centers)

    def error(solution, model, curved):
        residual, _ = camera.residual(solution, paths.frame, observed, model, curved)
        return abs(residual / paths.mm_per_pixel)

    def estimate(mask):
        # The prior was linear. Use it to find the blade tip before
        # separating the hub and blade corrections from sensor projection.
        train = weight * mask[paths.frame]
        pilot, shape = fit(camera, seed, paths.frame, observed, train)
        ends = tips(camera, pilot, shape, frames)
        ends = tuple(axis[mask[ends[0]]] for axis in ends)

        def solve(curved):
            return fit(camera, seed, paths.frame, observed, train, ends, curved)

        return ends, solve

    def summary(px):
        return np.percentile(px[keep], [50, 90, 99]).round(3)

    if exclude:
        for_fit = np.arange(len(seed))
        scores = np.empty((2, len(paths.frame)))
        for fold in range(8):
            mask = for_fit % 8 != fold
            _, solve = estimate(mask)
            held = ~mask[paths.frame]
            for i, curved in enumerate((False, True)):
                scores[i, held] = error(*solve(curved), curved)[held]
        for label, score in zip(("linear", "equidistant"), scores):
            print(label, "excluded centres px", summary(score))
        return None

    ends, solve = estimate(np.ones(len(seed), dtype=bool))
    track, change = solve(True)
    for label, solution, model, curved in [
        ("seed", seed, np.zeros(7), False),
        ("fit", track, change, True),
    ]:
        mm = abs(tip_residual(camera, ends, model))
        print(
            label,
            "centre px",
            summary(error(solution, model, curved)),
            len(mm),
            "tips, radial mm",
            np.percentile(mm, [50, 90]).round(2),
        )
    return track, change


def write_datum(path, change):
    """Emit the same datum for body kinematics, gear audio and shutter integration."""
    centre, axis, right, _ = shaft(change)
    with path.open("w") as out:
        out.write("// Generated by research/traveler/fit_rotor.py. Metres, right/forward/up.\n")
        for key, row in zip(
            ("hub", "axis", "right"), physical(np.stack((centre, axis, right))), strict=True
        ):
            values = ",".join(f"{v:.7f}" if abs(v) >= 0.5e-7 else "0." for v in row)
            out.write(f"const vec3 {key}=vec3({values});\n")
        out.write(f"const float centreSlope={change[5] / 1000.0:.7f};\n")
        out.write(f"const float centreBend={change[6] / 1000.0:.7f};\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Directory with grumman.luma")
    parser.add_argument("rig", type=Path, help="Staged output of fit_rig.py")
    parser.add_argument(
        "prior", type=Path, help="Track with the original linear scan (see rotor.md)"
    )
    parser.add_argument(
        "--check", action="store_true", help="Rotate the excluded frames through all eight folds"
    )
    args = parser.parse_args()
    frames = luma(args.source)
    seed = (
        np.fromfile(args.rig / "kerrville.track", dtype="<f4")
        .astype(float)
        .reshape(len(frames), 16)
    )
    prior = np.fromfile(args.prior, dtype="<f4").reshape(len(frames), 16)
    seed[:, 12:] = prior[:, 12:]
    profiles = np.load(args.rig / "profiles.npz")
    camera = Camera(seed, profiles)
    solution = calibrate(camera, seed, frames, args.check)
    if solution is None:
        return
    track, change = solution
    c, axis, right, _ = shaft(change)
    print("Hub, axis and right", physical(np.stack((c, axis, right))))
    print("Sweep terms in metres", change[5:] / 1000.0)
    speed = np.gradient(track[:, 12]) * 30 + 60 * np.pi
    print(
        "Median and peak angular speed residual",
        np.percentile(abs(speed - track[:, 15]), [50, 100]),
    )
    gap = (c - profiles["crest"]) @ axis
    if not np.all(np.isfinite(track)) or not np.all(gap > 0.08):
        raise ValueError("Invalid rotor solve or insufficient clearance")
    write_datum(args.rig / "traveler_axis.inc", change)
    track.astype("<f4").tofile(args.rig / "rotor.track")


if __name__ == "__main__":
    main()
