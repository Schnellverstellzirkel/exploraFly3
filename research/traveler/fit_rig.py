"""Measure the Traveler's rigid canopy, engine cover and dashboard with fit_rig.py."""

import argparse
import csv
from collections import defaultdict
from pathlib import Path

import aperture
import cabin
import contours
import numpy as np
import paired
from rigsolve import Profile, solve
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import Rotation

SUBDIVISIONS = 12


def sections():
    out = defaultdict(list)
    with Path(__file__).with_name("lofts.tsv").open() as stream:
        rows = csv.reader(stream, delimiter="\t")
        next(rows)
        for key, x, y, z in rows:
            out[key].append([float(x), float(y), float(z)])
    return {name: np.asarray(p) for name, p in out.items()}


def basis(n):
    # Same cubic as Mesh::loft. Repeat the end knots for the two end tangents.
    value = np.eye(n)
    tangent = np.gradient(value, axis=0)
    tangent[[0, -1]] *= 0.5
    spline = CubicHermiteSpline(np.arange(n), value, tangent)
    return spline(np.linspace(0, n - 1, (n - 1) * SUBDIVISIONS + 1))


def transverse(uv):
    normal = np.gradient(uv[:, :2], axis=0)[:, ::-1] * [-1.0, 1.0]
    return normal / np.linalg.norm(normal, axis=1, keepdims=True)


def scale_map(points, body):
    out = {body: np.ones(len(points))} if body else {}
    if body == "bow":
        # The near end of the bow can rake toward the port window. Use
        # the same rake on the flange, padding, wiring and mounting plate.
        out["rake"] = np.clip((980 - points[:, 0]) / 840.0, 0.0, 1.0)
    return out


class Measurements:
    def __init__(self, source):
        self.frames = cabin.luma(source)
        data = np.load(source / "head.npz")
        self.base = data["head"].astype(float)
        self.r = Rotation.from_rotvec(self.base[:, :3]).as_matrix()
        self.obs = data["obs"]
        self.obs[cabin.base] = np.nan
        self.prior = sections()

    def project(self, xyz):
        q = (self.r @ xyz.T).transpose(0, 2, 1) + self.base[:, None, 3:]
        return cabin.K[:2, 2] + cabin.K[0, 0] * q[:, :, :2] / q[:, :, 2:]

    def landmarks(self):
        points = cabin.anchors.copy()
        # The receding corner and the end of the visor rail stay visible
        # when the magnetic compass leaves the field of view.
        points[2:4] = [[1312.5, 24.5, 0.524], [1436.0, 13.0, 0.533]]
        for j, h in [(2, 18), (3, 12)]:
            xyz = cabin.unproject(points[j] + np.array([[0.0, 0.0, 0.0], [1, 0, 0], [0, 1, 0]]))
            self.obs[:, j] = contours.corner(
                self.frames, cabin.base, self.project(xyz), points[j, :2], (21, h)
            )
        groups = [
            ("screws", 0, 2, 10.0, None),
            ("rail", 2, 8, 2.0, None),
            ("port", 8, 11, 1.0, "light"),
            ("liner", 11, 12, 1.0, "bow"),
            ("cables", 12, 19, 0.49, "bow"),
            ("compass", 19, 31, 2.1, None),
            ("aerial", 31, 42, 0.62, "dashboard"),
        ]
        for name, j, k, weight, body in groups:
            samples = np.repeat(points[j:k], 2, axis=0)
            n = np.tile(np.eye(2), (len(self.frames), k - j, 1))
            uv = self.obs[:, j:k].reshape(len(self.frames), -1)
            mass = np.isfinite(uv) * weight
            if name == "rail":
                mass[:, :4] *= 4
            scales = scale_map(samples, body)
            if name not in ("liner", "aerial"):
                for station, row in enumerate(np.repeat(np.eye(k - j), 2, axis=1), j):
                    scales[f"tie{station}"] = row
            yield Profile(name, cabin.unproject(samples), scales, n, np.nan_to_num(uv), mass, 2.6)

    def estimate_return(self, points, n, uv, mass, name):
        # The reference eye cannot see the bottom of the window. Initialize
        # it with the median normal displacement over all the other views.
        side = self.prior["side"]
        target = side.copy()
        if name == "trim":
            target[:, 2] = self.prior["trim"][: len(side), 2]
        offsets = np.sum(n * (uv - points), axis=2)
        shift = np.full(len(side), np.nan)
        for j in range(len(shift)):
            near = abs(np.arange(points.shape[1]) - j * SUBDIVISIONS) < 3
            valid = (mass > 0) & near
            if valid.sum() > 40:
                shift[j] = np.median(offsets[valid])
        if np.isnan(shift[0]) and np.isfinite(shift[1:3]).all():
            shift[0] = min(2 * shift[1] - shift[2], shift[1] + 50)
        have = np.flatnonzero(np.isfinite(shift))
        if not len(have):
            raise ValueError(f"No support for the {name} return")
        move = np.interp(np.arange(len(shift)), have, shift[have])
        target[:, :2] += move[:, None] * transverse(side)
        revised = self.project(basis(len(target)) @ cabin.unproject(target))
        valid = abs(np.sum(n * (uv - revised), axis=2)) < 36.0
        return target, mass * valid

    def profiles(self):
        for name, body, sign, radius, weight, width in [
            ("seal", "bow", 1, 12, 0.15, 1.9),
            ("flange", "bow", -1, 11, 0.116, 2.0),
            ("crest", "nose", 1, 36, 0.122, 3.8),
            ("seam", "dashboard", -1, 25, 0.09, 3.0),
        ]:
            points = self.prior[name]
            curve = self.project(basis(len(points)) @ cabin.unproject(points))
            ((n, uv, mass),) = contours.edges(self.frames, curve, contours.single, sign, radius)
            yield profile(name, body, points, n, uv, mass, weight, width)
        points = self.prior["side"]
        curve = self.project(basis(len(points)) @ cabin.unproject(points))
        station = np.arange(curve.shape[1]) / SUBDIVISIONS
        observations = contours.edges(self.frames, curve, contours.double, station)
        for name, (n, uv, mass), weight, level in zip(
            ["side", "trim"], observations, [0.12, 0.12 * 0.77], [50, 21], strict=True
        ):
            target, filtered = self.estimate_return(curve, n, uv, mass, name)
            yield profile(name, "light", target, n, uv, filtered, weight, 2.7, level)


def profile(name, body, points, n, uv, mass, weight, width, level=50.0):
    direction = transverse(points) * points[:, 2:] / cabin.K[0, 0]
    return Profile(
        name,
        cabin.unproject(points),
        scale_map(points, body),
        n,
        np.sum(n * uv, axis=2),
        weight * np.clip(mass / level, 0.0, 1.0),
        width,
        basis(len(points)),
        np.column_stack((direction, np.zeros(len(points)))),
    )


def fit(source, verify=False):
    m = Measurements(source)
    controls = [*m.landmarks(), *m.profiles()]
    # Inverse standard deviations in the normal equations. The propeller
    # clearance and bow strongly constrain scale. The original dashboard
    # guess is uncertain. A tie can move only in depth along its own ray.
    priors = {"dashboard": 226.0, "nose": 2100.0, "bow": 2600.0, "light": 825.0, "rake": 760.0}
    priors.update({f"tie{j}": 1450.0 if j < 2 else 620.0 for j in range(31)})
    measured, layout = solve(cabin.K, m.base, controls, priors, cabin.base)
    # Estimate velocities from the rigid pilot solution. Correct the
    # observations before inferring the pose at the centre of exposure.
    rot = Rotation.from_rotvec(measured[:, :3]).as_matrix()
    for control in controls:
        xyz, _ = control.shape(layout)
        curve = xyz if control.basis is None else control.basis @ xyz
        x = (rot @ curve.T).transpose(0, 2, 1) + measured[:, None, 3:]
        uv = cabin.K[:2, 2] + cabin.K[0, 0] * x[..., :2] / x[..., 2:]
        shift = cabin.rolling_offset(uv)[control.frame, control.knot]
        control.data -= np.sum(control.n * shift, axis=1)
    measured, layout = solve(cabin.K, m.base, controls, priors, cabin.base)
    measured, layout = aperture.return_fit(m, controls, priors, measured, layout, verify)
    measured, layout = paired.survey(m.frames, controls, priors, measured, layout, verify)
    shapes = {}
    m.r = Rotation.from_rotvec(measured[:, :3]).as_matrix()
    m.base = measured
    for control in controls:
        xyz, _ = control.shape(layout)
        interp = control.basis
        curve = xyz if interp is None else interp @ xyz
        a, b = control.frame, control.knot
        projected = m.project(curve)[a, b]
        error = abs(control.data - np.sum(control.n * projected, axis=1))
        print(
            f"{control.name:11} {len(error):7} samples   median {np.median(error):.3f} px   p90 {np.percentile(error, 90):.3f} px"
        )
        if interp is not None:
            shapes[control.name] = xyz
    return measured, shapes, dict(zip(priors, layout[: len(priors)], strict=True))


def physical(xyz):
    return xyz[..., [0, 2, 1]] * [1.0, 1.0, -1.0]


def check(measured, shapes):
    if not np.all(np.isfinite(measured)) or np.max(abs(measured[:, 3:])) > 0.09:
        raise ValueError("Camera track lost")
    hub = np.array([0.13286, 2.25, -0.63571])
    axis = np.array([-0.09731, 0.99525, 0.00316])
    for name in ("crest", "seam"):
        curve = shapes[name]
        gap = (hub - physical(basis(len(curve)) @ curve)) @ axis
        print(f"Nearest {name} station to rotor {gap.min() * 1000:.1f} mm")
        if not np.all(gap > 0.08):
            raise ValueError(f"{name} enters propeller clearance")
    for a, b, sign in [("side", "trim", -1), ("seal", "flange", 1)]:
        path = basis(len(shapes[a]))
        x = path @ shapes[a]
        width = path @ (shapes[b] - shapes[a])
        winding = np.sum(np.cross(x[1:], x[:-1]) * width[:-1], axis=1)
        if not (np.all(sign * winding > 0) and np.all(np.linalg.norm(width, axis=1) > 0.004)):
            raise ValueError(f"Collapsed or crossed edges on {a}")


def emit(output, measured, shapes, scales):
    trim = sections()["trim"][len(shapes["side"]) :]
    inv = 1 - scales["bow"] - scales["rake"] * np.clip((980 - trim[:, 0]) / 840.0, 0.0, 1.0)
    shapes["trim"] = np.vstack((shapes["trim"], cabin.unproject(trim) / inv[:, None]))
    output.mkdir(exist_ok=True, parents=True)
    np.savez(output / "profiles.npz", **shapes)
    attribution = (
        "// Derived from the rigid fit in research/traveler/fit_rig.py. Metres, right/forward/up.\n"
    )
    with (output / "traveler_sections.inc").open("w") as out:
        out.write(attribution)
        for key in ["dashboard", "bow", "rake"]:
            out.write(f"constexpr double {key}Correction = {scales[key]:.9f};\n")
        for key, xyz in shapes.items():
            if key == "side":
                side = physical(xyz).round(7)
                n = np.cross(side[11] - side[6], side[6] - side[2])
                x, y, z = n / np.linalg.norm(n)
                out.write("// Fitted normal at the turned lip, before the independent lower post fit.\n")
                out.write(f"constexpr V3 lipNormal{{{x}, {y}, {z}}};\n")
            out.write(f"constexpr V3 {key}[]{{\n")
            for x, y, z in physical(xyz):
                out.write(f"    {{{x:.7f}, {y:.7f}, {z:.7f}}},\n")
            out.write("};\n")
    light = physical(shapes["side"])
    normal = np.linalg.svd(light - light.mean(axis=0))[2][-1]
    normal *= np.sign(normal[1])
    right = np.cross(normal, [0.0, 0.0, 1.0])
    right /= np.linalg.norm(right)
    vectors = {
        "portNormal": normal,
        "portRight": right,
        "portUp": np.cross(right, normal),
        "portCorner": light[7],
    }
    with (output / "traveler_pane.inc").open("w") as out:
        out.write(attribution)
        for name, (x, y, z) in vectors.items():
            out.write(f"const vec3 {name}=vec3({x:.7f},{y:.7f},{z:.7f});\n")
    # Keep the independent world solve and rotor channels byte-for-byte.
    repository = Path(__file__).resolve().parents[2]
    track = np.fromfile(repository / "assets/kerrville.track", dtype="<f4").reshape(
        len(measured), 16
    )
    track[:, 6:12] = measured
    track.tofile(output / "kerrville.track")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Folder with head.npz and grumman.luma")
    parser.add_argument("output", type=Path, help="Staging directory")
    parser.add_argument("--check", type=Path, help="Optional 720-line fastener observations")
    args = parser.parse_args()
    measured, shapes, scales = fit(args.source, args.check is not None)
    check(measured, shapes)
    if args.check:
        cabin.check(args.source, args.check, measured, rolling=True)
    emit(args.output, measured, shapes, scales)


if __name__ == "__main__":
    main()
