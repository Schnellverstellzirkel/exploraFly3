"""Profile focal length and radial distortion in native output pixels.

No device specifications, known aircraft dimensions or geolocation enter the fit.
See glasses.md for assumptions and the sign convention.
"""

import argparse

import numpy as np
from scipy.optimize import minimize, minimize_scalar
from scipy.spatial.transform import Rotation

from glasses_data import CACHE, GROUND

HALF_WIDTH = 640.
CENTRE = np.array([640., 360.])


def perspective(xy, f, d):
    """Displayed coordinates relative to the principal point -> rays with z=1."""
    r2 = np.sum(xy ** 2, axis=-1, keepdims=True) / HALF_WIDTH ** 2
    return np.concatenate([xy / (f * (1 + d * r2)), np.ones_like(r2)], axis=-1)


def forward(xy, d):
    """Inverse of the division model on its monotone branch."""
    r2 = np.sum(xy ** 2, axis=-1, keepdims=True) / HALF_WIDTH ** 2
    root = np.sqrt(np.maximum(1 - 4 * d * r2, 1.e-8))
    return 2 / (1 + root), root


def fov(f, d, center=CENTRE):
    """Angle at the principal row, principal column and top-left diagonal."""
    x, y = center
    bounds = np.array([[[0., y], [1280., y]],
                       [[x, 0.], [x, 720.]],
                       [[0., 0.], [1280., 720.]]])
    rays = perspective(bounds - center, f, d)
    unit = rays / np.linalg.norm(rays, axis=-1, keepdims=True)
    return np.degrees(np.arccos(np.clip(np.sum(unit[:, 0] * unit[:, 1], axis=1), -1, 1)))


def pairs_for(start):
    rows = []
    with np.load(CACHE / f"pairs{start}.npz") as arrays:
        for name, points in arrays.items():
            first, last = map(int, name.split("_"))
            left, right = [4 * np.interp(first / 30, GROUND[:, 0], v)
                           for v in GROUND.T[1:]]
            line = [(left - right) / 1280, 1., -left]
            rows.append((first, last, points[:, :2], points[:, 2:], line))
    return rows


class Airborne:
    """One rotation and optional depth-dependent translation or zoom per pair."""
    def __init__(self, pairs, test=False):
        self.n = len(pairs)
        cols = max(len(row[2]) for row in pairs)
        self.x, self.y = np.zeros((2, self.n, cols, 2))
        self.line = np.zeros((self.n, 3))
        self.train, self.test = np.zeros((2, self.n, cols))
        for i, (_, _, p, q, line) in enumerate(pairs):
            size = len(p)
            self.x[i, :size], self.y[i, :size] = p, q
            self.line[i] = line
            if test:
                # Reserve every third point in x order for an independent residual.
                order = np.argsort(p[:, 0])
                self.test[i, order[1::3]] = 1
                self.train[i, :size] = 1 - self.test[i, :size]
            else:
                self.train[i, :size] = self.test[i, :size] = 1

    def residual(self, f, d=0., center=CENTRE, mode="plane", offset=0., steps=5):
        a = perspective(self.x - center, f, d)
        b = perspective(self.y - center, f, d)
        n = self.line.copy()
        n[:, 2] = (n[:, 2] + n[:, :2] @ center + offset) / f
        depth = np.sum(a * n[:, None, :], axis=-1, keepdims=True)
        cross = a.transpose(0, 2, 1) @ (b * self.train[:, :, None])
        left, _, right = np.linalg.svd(cross)
        left[:, :, 2] *= np.linalg.det(left @ right)[:, None]
        world = a @ (left @ right)
        mag = np.ones((self.n, 1, 1))
        zoom = mode in ("zoom", "both")
        plane = mode in ("plane", "both")
        for j in range(steps + 1):
            plane_xy = world[:, :, :2] / world[:, :, 2:]
            screen = plane_xy * (mag * f)
            gain, root = forward(screen, d)
            error = gain * screen - (self.y - center)
            if j == steps:
                return np.linalg.norm(error, axis=-1), mag.ravel()

            # Linearize a small three-axis rotation on the left. Additional
            # columns are log magnification and translation per unit height.
            u, v = plane_xy[:, :, 0], plane_xy[:, :, 1]
            dx = [-u * v, 1 + u ** 2, -v]
            dy = [-1 - v ** 2, u * v, u]
            if zoom:
                dx.append(u)
                dy.append(v)
            if plane:
                z = depth[:, :, 0] / world[:, :, 2]
                zero = np.zeros_like(z)
                dx.extend((z, zero, -z * u))
                dy.extend((zero, z, -z * v))
            jac = np.stack((np.stack(dx, axis=-1), np.stack(dy, axis=-1)), axis=2)
            if d:
                # Differentiate the forward mapping before scoring in pixels.
                dot = np.sum(screen[:, :, :, None] * jac, axis=2)
                derivative = 2 * d * gain / (HALF_WIDTH ** 2 * root)
                jac += (screen * derivative)[:, :, :, None] * dot[:, :, None, :]
            jac *= (gain * mag * f)[:, :, :, None]
            jac = jac.reshape(self.n, -1, len(dx))
            weights = self.train / np.sqrt(1 + np.sum(error ** 2, axis=2))
            jw = (jac * np.repeat(weights, 2, axis=1)[:, :, None]).transpose(0, 2, 1)
            update = np.linalg.solve(jw @ jac, -jw @ error.reshape(self.n, -1, 1))[:, :, 0]
            world = world @ Rotation.from_rotvec(update[:, :3]).as_matrix().transpose(0, 2, 1)
            if zoom:
                mag *= np.exp(update[:, 3:4, None])
            if plane:
                world += update[:, None, -3:] * depth
        raise AssertionError("unreachable")

    def loss(self, f, **kw):
        distances, _ = self.residual(f, **kw)
        robust = np.sqrt(1 + distances ** 2) - 1
        return np.mean(np.sum(robust * self.train, axis=1) / self.train.sum(axis=1))

    def focus(self, **kw):
        fit = minimize_scalar(lambda f: self.loss(f, **kw), bounds=(400., 2200.),
                              method="bounded", options={"xatol": .05})
        if not fit.success:
            raise RuntimeError(fit.message)
        return fit.x

    def free(self, mode="plane", principal=False):
        # Reparameterize the valley of nearly constant cubic yaw response.
        # Both inferred f and distortion are still free variables.
        def decode(z):
            d = z[1] * .03
            inv = (.64 / z[0]) ** 2 - 3 * d
            center = CENTRE + 100 * z[2:] if principal else CENTRE
            return HALF_WIDTH / np.sqrt(max(.02, inv)), d, center

        def loss(z):
            f, d, center = decode(z)
            return self.loss(f, d=d, center=center, mode=mode)

        limits = [(.65, 1.35), (-3., 3.)] + ([(-3., 3.)] * 2 if principal else [])
        opt = minimize(loss, [1.] + [0.] * (len(limits) - 1), method="L-BFGS-B",
                       bounds=limits, options={"ftol": 1.e-10, "maxiter": 70, "eps": 1.e-6})
        if not opt.success:
            raise RuntimeError(opt.message)
        return decode(opt.x)


def describe(pairs, label, mode="plane", d=0., center=CENTRE, offset=0., free=False):
    model = Airborne(pairs)
    if free:
        f, d, center = model.free(mode, principal=(free == "principal"))
    else:
        f = model.focus(mode=mode, d=d, center=center, offset=offset)
    arguments = dict(d=d, center=center, offset=offset, mode=mode)
    errors, zoom = model.residual(f, **arguments)
    q50, q90 = np.percentile(errors[model.test > 0], (50, 90))
    print(f"{label} {mode} n={model.n}/{int(model.train.sum())} f={f:.2f} d={d:.5f} "
          f"centre={np.round(center, 1)} FoV={np.round(fov(f, d, center), 2)} "
          f"cost={model.loss(f, **arguments):.6f} q50/90={q50:.3f}/{q90:.3f} "
          f"zoom10/90={np.round(np.percentile(zoom, (10, 90)), 4)}", flush=True)


def report(groups):
    all_pairs = sum(groups, [])
    for label, rows in zip(("first", "second", "third"), groups):
        describe(rows, label, "rot")
        describe(rows, label)
    for mode in ("rot", "zoom", "plane", "both"):
        describe(all_pairs, "all", mode)
    describe(pairs_for(1368), "1080p repeat")
    for d in (-.015, .015, .030):
        describe(all_pairs, "distortion profile", d=d)
    describe(all_pairs, "free radial", free=True)
    describe(all_pairs, "free center", free="principal")


def sensitivity(groups):
    all_pairs = sum(groups, [])
    for i in range(len(groups)):
        subset = sum(groups[:i] + groups[i + 1:], [])
        describe(subset, f"omit {i}")
        # Hold out the entire time window for intrinsics. Fit extrinsics
        # on two thirds of its points and test the remaining third.
        train = Airborne(subset)
        test = Airborne(groups[i], test=True)
        for f, d, center in ((train.focus(), 0., CENTRE), train.free()):
            err, _ = test.residual(f, d=d, center=center)
            print(f"holdout {i} f={f:.1f} d={d:.5f} "
                  f"q50/90={np.round(np.percentile(err[test.test > 0], (50, 90)), 4)}")
    for offset in (-40., 40.):
        describe(all_pairs, f"horizon offset {offset:g}", offset=offset)
    for speed in (250, 400, 600):
        subset = [row for row in all_pairs if
                  30 * np.linalg.norm(np.median(row[3] - row[2], axis=0)) >
                  speed * (row[1] - row[0])]
        describe(subset, f"speed>{speed}")
    for delta in ((-100, 0), (100, 0), (0, -100), (0, 100)):
        describe(all_pairs, f"offset {delta}", center=CENTRE + delta)
    describe(all_pairs, "free with zoom", mode="both", free=True)


def verify():
    # Project synthetic 3D plane points by a separate scalar quadratic root.
    rng = np.random.default_rng(42)
    f = 926.
    expected = 2 * np.arctan(np.array([640., 360., np.hypot(640., 360.)]) / f)
    np.testing.assert_allclose(fov(f, 0.), np.degrees(expected), rtol=1.e-12)
    print("Recommendation f=1050 H/V/D", fov(1050., 0.))
    for d in (-.025, 0., .030):
        pairs = []
        for i in range(5):
            p = rng.uniform((-500., -65.), (500., 320.), (85, 2))
            ray = np.column_stack((p, f * (1 + d * np.sum(p * p, axis=1) / 640 ** 2)))
            orientation = Rotation.from_euler("xyz", (.04, (i - 2) * .10, .03))
            z = ray @ np.array([0., 1., 110 / f])
            coords = orientation.apply(ray / z[:, None]) + [.014, -.001, -.026]
            target = f * coords[:, :2] / coords[:, 2:]
            if d:
                coeff = d * np.sum(target * target, axis=1) / 640 ** 2
                factor = (1 - np.sqrt(1 - 4 * coeff)) / (2 * coeff)
                target *= factor[:, None]
            pairs.append((i, i + 1, p + CENTRE, target + CENTRE, [0., 1., -250.]))
        model = Airborne(pairs)
        distances, _ = model.residual(f, d=d, steps=8)
        fhat, dhat, _ = model.free()
        print(f"d={d} max residual {distances.max():.4g} px "
              f"recovered f={fhat:.5f}, d={dhat:.7f}")
        assert distances.max() < 1.e-6
        assert abs(fhat - f) < .5 and abs(dhat - d) < .0002


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=("verify", "report", "sensitivity"))
    stage = parser.parse_args().stage
    if stage == "verify":
        verify()
    else:
        data = [pairs_for(t) for t in (1188, 1974, 2256)]
        (report if stage == "report" else sensitivity)(data)
