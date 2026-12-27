"""Fit a convex transparency in a reference eye frame. No pixel data in the fit."""

import argparse
from pathlib import Path

import numpy as np
from fit_rig import physical
from header import arc
from scipy.optimize import least_squares, nnls
from scipy.spatial import Delaunay


def unit(a):
    return a / np.linalg.norm(a, axis=-1, keepdims=True)


def bearing(p):
    return p[:, [0, 2]] / p[:, 1:2]


def rays(s):
    return np.column_stack((s[:, 0], np.ones(len(s)), s[:, 1]))


def aperture(upper, lower, count):
    """Sample from seal to sill at equal fractional lengths along both boundaries."""

    def sample(edge):
        distance = np.r_[0, np.cumsum(np.linalg.norm(np.diff(edge, axis=0), axis=1))]
        stations = np.linspace(0, distance[-1], 2 * count)
        return np.column_stack([np.interp(stations, distance, axis) for axis in edge.T])

    t = np.linspace(0, 1, count)[:, None, None]
    return bearing(((1 - t) * sample(upper) + t * sample(lower)).reshape(-1, 3))


class Screen:
    """A positive sum of smooth homogeneous bends and an unconstrained plane."""

    radius = 0.12

    def __init__(self, targets, outline):
        # Evenly spaced axes, with bends centred across the aperture.
        direction = np.arange(48) * np.pi / 48
        axes = np.column_stack((np.cos(direction), np.sin(direction)))
        extents = bearing(outline) @ axes.T
        knots = np.linspace(extents.min(axis=0), extents.max(axis=0), 36)
        bends = np.column_stack((np.tile(axes[:, 0], 36), -knots.ravel(), np.tile(axes[:, 1], 36)))

        # Minimize physical depth errors to first order. Project out the
        # affine columns exactly, leaving a non-negative solve for curvature.
        base = rays(bearing(targets))
        weights = targets[:, 1:2] ** 2
        data = np.column_stack([np.hypot(base @ bends.T, self.radius), 1.0 / targets[:, 1]])
        affine = np.linalg.lstsq(base * weights, data * weights, rcond=None)[0]
        residual = (data - base @ affine) * weights

        # Frobenius bending energy sampled over the angular hull plus an
        # integral penalty on mean curvature. d² hypot(x,k) = k²/hypot(x,k)³.
        domain = Delaunay(bearing(outline))
        low, high = bearing(outline).min(0), bearing(outline).max(0)
        q = np.mgrid[low[0] : high[0] : 20j, low[1] : high[1] : 10j].reshape(2, -1).T
        grid = rays(q[domain.find_simplex(q) >= 0])
        h = 0.001 * self.radius**2 / (len(grid) ** 0.5 * np.hypot(grid @ bends.T, self.radius) ** 3)
        u, v = bends[:, 0], bends[:, 2]
        penalty = np.vstack(
            (h * u * u, np.sqrt(2) * h * u * v, h * v * v, h.sum(0) / len(grid) ** 0.5)
        )
        mass, _ = nnls(
            np.vstack((residual[:, :-1], penalty)), np.r_[residual[:, -1], np.zeros(len(penalty))]
        )
        selected = mass > 1.0e-8
        self.linear = affine[:, -1] - affine[:, :-1] @ mass
        self.axes = bends[selected]
        self.mass = mass[selected]

    def depth(self, s):
        d = rays(s)
        return 1.0 / (d @ self.linear + np.hypot(d @ self.axes.T, self.radius) @ self.mass)

    def planes(self, s):
        t = rays(s) @ self.axes.T
        weight = self.mass / np.hypot(t, self.radius)
        n = self.linear + (t * weight) @ self.axes
        n[:, 1] += self.radius**2 * weight.sum(1)
        return n


def matrix(row):
    x, y, z, a, b, c = row[3:9]
    return np.array([[x, a, b], [a, y, c], [b, c, z]])


def metric(p, n, params):
    gradients = []
    for row in params.reshape(2, -1):
        gradient = row[:3] + p @ matrix(row) + (p @ row[9:, None]) ** 2 * row[9:]
        gradients.append(gradient - np.sum(gradient * n, axis=1, keepdims=True) * n)
    return np.stack(gradients, axis=1)


def flatten(screen, reference, upper, lower):
    # Fit the Jacobian on the surface, allowing free rotation. Integrable by
    # construction because these are gradients of two scalar polynomials.
    centre = reference.mean(0)
    normal = np.linalg.svd(reference - centre, full_matrices=False)[2][-1]
    normal *= np.sign(normal[1])
    right = unit(np.cross(normal, [0.0, 0.0, 1.0]))
    initial = np.stack((right, np.cross(right, normal)))
    seed = np.column_stack((initial, np.zeros((2, 6)), 0.8 * initial)).ravel()

    def sample(count):
        q = aperture(upper, lower, count)
        return rays(q) * screen.depth(q)[:, None] - centre, unit(screen.planes(q))

    p, n = sample(16)

    def error(v):
        u, w = metric(p, n, v).transpose(1, 0, 2)
        return np.r_[
            np.sum(u * u, 1) - 1,
            np.sum(w * w, 1) - 1,
            np.sqrt(2) * np.sum(u * w, 1),
            0.01 * (v - seed),
        ]

    fit = least_squares(error, seed, max_nfev=100)
    check, normals = sample(51)
    t = metric(check, normals, fit.x)
    det = np.sum(np.cross(t[:, 1], t[:, 0]) * normals, axis=1)
    if det.min() < 0.5:
        raise ValueError("Material chart folded or collapsed")
    print(
        "relative metric error (%)",
        np.percentile(abs(np.linalg.svd(t, compute_uv=False) - 1) * 100, [50, 90, 100]).round(3),
    )
    return centre, fit.x.reshape(2, -1)


def emit(output, screen, centre, metric_map):
    def numbers(row):
        return ", ".join(f"{val:.9f}" for val in row)

    def glvec(row):
        return "vec3(" + numbers(row) + ")"

    with output.open("w") as out:
        print("// Generated from 3D rim measurements by research/traveler/windscreen.py.", file=out)
        print("#ifdef __cplusplus", file=out)
        print("constexpr V3 plane{" + numbers(screen.linear) + "};", file=out)
        print(f"constexpr double radius = {screen.radius};", file=out)
        print("constexpr Bend profile[]{", file=out)
        for axis, mass in zip(screen.axes, screen.mass, strict=True):
            print("    {{" + numbers(axis) + "}, " + f"{mass:.9f}" + "},", file=out)
        print("};", file=out)
        print("#else", file=out)
        print("const vec3 chartCentre = " + glvec(centre) + ";", file=out)
        for name, row in zip("UV", metric_map, strict=True):
            print("const vec3 linear" + name + " = " + glvec(row[:3]) + ";", file=out)
            print(
                "const mat3 bend"
                + name
                + " = mat3(\n    "
                + ",\n    ".join(map(glvec, matrix(row)))
                + ");",
                file=out,
            )
            print("const vec3 cubic" + name + " = " + glvec(row[9:]) + ";", file=out)
        print("#endif", file=out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    args = parser.parse_args()
    shapes = np.load(args.cache / "profiles.npz")
    seal, seam = [physical(shapes[key]) for key in ("seal", "seam")]
    upper, lower = arc(seal, 5), arc(seam, 6)
    pins = np.vstack((seal, seam))
    rim = np.vstack((upper, lower))
    screen = Screen(rim, pins)
    error = abs(screen.depth(bearing(rim)) - rim[:, 1])
    print(
        len(screen.mass),
        "active bends, absolute rim depth errors (mm)",
        np.percentile(error * 1000, [50, 90, 100]).round(2),
    )
    held = []
    for k in range(4):
        test = np.arange(len(pins)) % 4 == k
        test[[0, len(seal) - 1, len(seal), -1]] = False
        # Only the angular support of omitted pins is available to the dictionary.
        model = Screen(pins[~test], pins)
        held.extend(abs(model.depth(bearing(pins[test])) - pins[test, 1]))
    print(
        len(held),
        "withheld depths (mm)",
        np.percentile(np.array(held) * 1000, [50, 90, 100]).round(2),
    )
    centre, chart = flatten(screen, pins, upper, lower)
    emit(args.cache / "traveler_wind.inc", screen, centre, chart)


if __name__ == "__main__":
    main()
