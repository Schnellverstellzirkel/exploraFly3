"""Refine the external poses in the Kerrville track by sparse multi-view adjustment."""

import argparse
from pathlib import Path

import numpy as np
import rollout
import sightlines
import skytrack
from scipy import sparse
from scipy.ndimage import gaussian_filter1d, map_coordinates
from scipy.sparse.linalg import spsolve
from scipy.spatial.transform import Rotation
from sightmarks import Airfield, dot, project, rolling, unit


def mv(a, b):
    return np.einsum("nij,nj->ni", a, b)


def block_diag(a):
    n, h, w = a.shape
    return sparse.bsr_matrix(
        (a, np.arange(n), np.arange(n + 1)), shape=(h * n, w * n)
    ).tocsr()


class Bundle:
    """One local tangent frame and inverse distance for each static feature.

    The centre is arbitrary. Feature positions are re-estimated jointly
    with the camera at every iteration, including very distant points.
    """

    def __init__(self, track, observations, ground):
        _, self.id, self.count = np.unique(
            observations[:, 0], return_inverse=True, return_counts=True
        )
        self.indptr = np.r_[0, self.count.cumsum()]
        self.k = observations[:, 1].astype(int)
        self.uv = observations[:, 2:4]
        self.ground = ground
        self.conf = (
            1.0 / (0.75 + observations[:, 4] * 0.12 + observations[:, 5] * 0.61) ** 2
        )
        # A long run on a single corner is correlated. Avoid treating
        # the observations as hundreds of independent measurements.
        self.conf /= np.sqrt(np.maximum(1.0, self.count[self.id] / 24.0))
        # Estimate a range interval from the source rays. The terrain is
        # useful below the skyline, with tighter uncertainty over pavement.
        origin, axis = self.bearings(track)
        slope = np.maximum(0.001, -axis[:, 2])
        z = np.interp(origin[:, 1], [0, 600], [0, 2.57])
        for _ in range(5):
            distance = np.clip((origin[:, 2] - z) / slope, 8.0, 6500.0)
            x, y, _ = (origin + distance[:, None] * axis).T
            z = self.ground.z(x, y)
        self.paint = (abs(x) < 14.8) & (y >= 0.0) & (y < 1600.0) & (axis[:, 2] < -0.012)
        surface = (axis[:, 2] < -0.032) & (distance < 850.0) & (origin[:, 2] > z + 1.0)
        self.surface = surface | self.paint
        self.rho = np.where(self.surface, 1.0 / distance, 1.0 / 2000.0)
        # Keep elevated objects distinct from the very flat runway.
        self.sigma = np.where(self.paint, 0.042, np.where(abs(x) < 48.0, 1.15, 5.2))

    def total(self, a):
        return np.add.reduceat(a, self.indptr[:-1], axis=0)

    def bearings(self, q):
        r = mv(skytrack.view(q)[self.k], skytrack.rays(self.uv))
        return self.total(q[self.k, :3]) / self.count[:, None], unit(
            self.total(unit(r))
        )

    def linear(self, q, scale, check=False):
        frame, index, uv = self.k, self.id, self.uv
        rotation = skytrack.view(q)
        origin, axis = self.bearings(q)
        x_axis = unit(np.cross(axis, [0.0, 0.0, 1.0]))
        tangent = np.stack((x_axis, np.cross(x_axis, axis)), axis=2)
        r = origin[index] - q[frame, :3]
        rays = np.concatenate((tangent[index], r[:, :, None]), axis=2)
        previous = np.maximum(0, frame - 1)
        j = np.zeros((len(uv), 2, 3))
        j[:, 0, 0], j[:, 1, 2] = 1575.0, -1575.0
        param = np.zeros_like(origin)
        param[:, 2] = self.rho
        for iteration in range(6):
            rho = np.clip(param[:, 2], 1.0 / 18000.0, 1.0 / 6.0)
            d = axis + mv(tangent, param[:, :2])
            point = d[index] + r * rho[index, None]
            eye = np.einsum("ni,nij->nj", point, rotation[frame])
            last = point + rho[index, None] * (q[frame, :3] - q[previous, :3])
            prev = np.einsum("ni,nij->nj", last, rotation[previous])
            projected = skytrack.image(eye)
            residual = uv - projected - rolling(projected, skytrack.image(prev))
            z = np.maximum(eye[:, 1], 0.05)
            j[:, 0, 1] = -1575.0 * eye[:, 0] / z
            j[:, 1, 1] = 1575.0 * eye[:, 2] / z
            gradient = j @ rotation[frame].transpose(0, 2, 1) / z[:, None, None]
            feat = gradient @ rays
            sigma = max(6.0 * 0.53**iteration, scale)
            weight = self.conf / (1.0 + dot(residual, residual) / sigma**2)
            wt = weight[:, None, None] * feat.transpose(0, 2, 1)
            info = self.total(wt @ feat)
            rhs = self.total(mv(wt, residual))
            # The diagonal regularizer remains weak for distant features.
            # Couple the nearer observations to a tangent plane on the DEM.
            pos = origin + d / rho[:, None]
            x, y, h = pos.T
            altitude = self.ground.z(x, y)
            normal = np.column_stack(
                (
                    self.ground.z(x - 0.5, y) - self.ground.z(x + 0.5, y),
                    self.ground.z(x, y - 0.5) - self.ground.z(x, y + 0.5),
                    np.ones(len(x)),
                )
            )
            height = h - altitude
            plane = np.column_stack(
                (
                    np.einsum("ni,nij->nj", normal, tangent),
                    dot(normal, origin - pos),
                )
            )
            uncertainty = self.sigma * rho
            strength = self.surface / (uncertainty**2 + (rho * height / 2.8) ** 2)
            info += strength[:, None, None] * plane[:, :, None] * plane[:, None, :]
            rhs -= (strength * rho * height)[:, None] * plane
            prior = 1.0 / np.maximum(1.0 / 1400.0, 0.9 * self.rho) ** 2
            info[:, 2, 2] += prior
            rhs[:, 2] += prior * (self.rho - rho)
            info += np.eye(3)[None] * 1.0e-6
            inv = np.linalg.inv(info)
            delta = mv(inv, rhs)
            param += delta
            param[:, 2] = np.clip(param[:, 2], 1.0 / 18000.0, 1.0 / 6.0)
        if check:
            return residual, pos[index], weight

        # Eliminate each feature's three unknowns. Keep cross-frame
        # terms so a common landmark constrains the whole trajectory.
        h = np.cross(gradient, point[:, None, :])
        a = q[frame, 3:4]
        angles = np.stack(
            (
                -h[:, :, 2],
                h[:, :, 0] * np.cos(a) - h[:, :, 1] * np.sin(a),
                np.einsum("nij,nj->ni", h, rotation[frame, :, 1]),
            ),
            axis=2,
        )
        camera = np.concatenate((-rho[index, None, None] * gradient, angles), axis=2)
        w_c = weight[:, None, None] * camera.transpose(0, 2, 1)
        cross = wt @ camera
        ij = frame, self.indptr
        shape = len(origin) * 3, 6 * len(q)
        block = sparse.bsr_matrix((cross, *ij), shape=shape)
        active = sparse.bsr_matrix((inv[index] @ cross, *ij), shape=shape)
        A = np.zeros((len(q), 6, 6))
        g = np.zeros((len(q), 6))
        np.add.at(A, frame, w_c @ camera)
        np.add.at(g, frame, mv(w_c, residual))
        return block_diag(A) - (
            block.T @ active
        ).tocsr(), g.ravel() - active.T @ rhs.ravel()


def body(pose, track):
    camera = Rotation.from_matrix(skytrack.view(pose))
    cabin = camera * Rotation.from_rotvec(track[:, [6, 8, 7]] * [1, 1, -1])
    # Same shaft, datum twist and stations as traveler_body.hpp.
    forward = unit(np.array([-0.0845251, 0.9964191, 0.0021412]))
    tangent = np.array([0.9964213, 0.0845253, 0])
    roll = np.deg2rad(4.55)
    up = np.cross(
        tangent * np.cos(roll) + np.cross(tangent, forward) * np.sin(roll), forward
    )
    aircraft = cabin * Rotation.from_matrix(
        np.column_stack((np.cross(forward, up), forward, up))
    )
    centre = pose[:, :3] + camera.apply(track[:, [9, 11, 10]] * [1, 1, -1])
    centre += cabin.apply([0.1393877, 2.2491170, -0.6261292])
    centre -= aircraft.apply([0.0, 0.0254 * (86.0 - 7.6), 0.0])
    return np.column_stack((centre, aircraft.as_euler("ZXY") * [-1.0, 1.0, 1.0]))


class Prior:
    """Linearise body-frame motion once around the original cabin solution."""

    def __init__(self, base, gear):
        n = len(base)
        q = base[:, :6]
        self.q0 = q
        state = body(q, base)
        # Work in body coordinates for the regularizer. A head turn
        # during the flare cannot accelerate the entire airframe.
        h = np.eye(6) * 1.0e-6
        g = np.stack([(body(q + v, base) - state) * 1.0e6 for v in h], axis=2)
        transform = block_diag(g)
        # The available baseline shrinks close to the runway. Keep the
        # surveyed height and station better constrained near contact.
        phase = np.clip((q[:, 1:2] + 105.0) / 390.0, 0.0, 1.0)
        sigma = (1.0 - phase) * [1.4, 2.1, 0.64, 0.003, 0.0019, 0.0035] + phase * [
            0.32,
            0.90,
            0.048,
            0.006,
            0.002,
            0.0028,
        ]
        anchor = sparse.diags(sigma.ravel() ** -2)

        def difference(order, sigma):
            coeff = np.diff(np.eye(order + 1), n=order, axis=0)[0] * 30.0**order
            d = sparse.diags(coeff, np.arange(order + 1), shape=(n - order, n))
            return sparse.kron(d, sparse.diags(1.0 / np.array(sigma)), format="csr")

        speed = difference(1, [1.85, 2.4, 0.82, 0.060, 0.055, 0.109])
        accel = difference(2, [0.26, 0.64, 0.54, 0.23, 0.42, 0.61])
        jerk = difference(3, [1.6, 1.6, 1.7, 6.0, 8.0, 10.0])
        # Coordinated flight supplies a weak lateral expectation. A
        # slip or touchdown is allowed to violate this relationship.
        lean = state[1:-1, 5]
        bank = np.zeros((n - 2, 6))
        bank[:, 0] = 9.81 * np.tan(lean) / 0.26
        # Test short-term consistency with the motion the engine will
        # hand the pilot. Use its local quadratic velocity stencil and
        # integrate one exposure interval with a trapezoid.
        offsets = np.arange(-7, 8)
        centre = np.clip(np.arange(n), 7, n - 8)
        square = offsets**2 - np.mean(offsets**2)
        weights = offsets / np.sum(offsets**2) + 2.0 * (np.arange(n) - centre)[
            :, None
        ] * square / np.sum(square**2)
        velocity_rows = np.repeat(np.arange(n), len(offsets))
        velocity_cols = (centre[:, None] + offsets).ravel()
        derivative = sparse.csr_matrix(
            (weights.ravel(), (velocity_rows, velocity_cols)), shape=(n, n)
        )
        delta = sparse.diags([-1.0, 1.0], [0, 1], shape=(n - 1, n))
        trap = sparse.diags([0.5, 0.5], [0, 1], shape=(n - 1, n))
        # Dynamic pressure sets the available angular authority. Once
        # on the mains, the wheel track also resists side slip.
        speed2 = np.sum((30.0 * np.diff(state[:, :3], axis=0)) ** 2, axis=1)
        pressure = np.clip(speed2 / 1600.0, 0.43, 1.30)
        on_ground = np.mean(gear.support[1:], axis=1)
        fit = np.tile([0.008, 0.016, 0.005, 0.000115, 0.000160, 0.00023], (n - 1, 1))
        fit[:, 3:] *= (pressure * (1.0 - 0.67 * on_ground))[:, None]
        agreement = sparse.diags(1.0 / fit.ravel()) @ sparse.kron(
            delta - trap @ derivative, sparse.eye(6), format="csr"
        )
        curved = accel.T @ accel + jerk.T @ jerk + agreement.T @ agreement
        normal = speed.T @ speed + curved
        # Sideslip is bounded by the strip crosswind, yaw and uncertainty
        # of the camera to fuselage angle.
        data = np.zeros((n - 1, 2, 6))
        yaw = (state[1:, 3] + state[:-1, 3]) * 0.5
        v = np.diff(state[:, :2], axis=0) * 30.0
        side = np.column_stack((np.cos(yaw), -np.sin(yaw)))
        swing = -np.column_stack((np.sin(yaw), np.cos(yaw)))
        data[:, 0, :2] = -30.0 * side
        data[:, 1, :2] = 30.0 * side
        data[:, :, 3] = 0.5 * dot(swing, v)[:, None]
        rows = np.arange(n - 1)[:, None] + np.zeros((1, 12), int)
        cols = np.arange(n - 1)[:, None] * 6 + np.arange(12)
        slip = sparse.csr_matrix(
            (data.ravel(), (rows.ravel(), cols.ravel())), shape=(n - 1, n * 6)
        )
        strength = 1.0 / (0.27 - 0.04 * on_ground) ** 2
        normal += slip.T @ sparse.diags(strength) @ slip
        self.H = anchor + transform.T @ normal @ transform
        target = accel.T @ bank.ravel() - curved @ state.ravel()
        target -= slip.T @ (strength * dot(side, v))
        velocity = state.copy()
        velocity[:, :3] = 0.0
        self.g = transform.T @ (target - speed.T @ (speed @ velocity.ravel()))

    def linear(self, q):
        return self.H, self.g - self.H @ (q - self.q0).ravel()


class Gear:
    """Infer a light initial contact and a supported rollout after touchdown."""

    def __init__(self, track, surface):
        self.track = track
        self.surface = surface
        k = np.arange(len(track))
        below = self.height(track[:, :6]) < 0.0
        if not np.all(np.any(below, axis=0)):
            raise ValueError("The initial trajectory must include main wheel contact")
        onset = np.argmax(below, axis=0)
        self.support = k[:, None] >= onset[None, :]

    def height(self, q):
        r = body(q, self.track)
        gear = np.array(
            [
                [-49.5 * 0.0254, -14.15 * 0.0254, -1.12],
                [49.5 * 0.0254, -14.15 * 0.0254, -1.12],
            ]
        )
        p = r[:, None, :3] + gear @ skytrack.view(r).transpose(0, 2, 1)
        return p[:, :, 2] - self.surface.z(p[:, :, 0], p[:, :, 1])

    def blocks(self, q):
        gap = self.height(q)
        r = body(q, self.track)
        step = np.gradient(r[:, :3], 1.0 / 30.0, axis=0)
        local = np.einsum("ni,nij->nj", step, skytrack.view(r))
        alpha = np.arctan2(-local[:, 2], local[:, 1])
        speed = np.linalg.norm(step, axis=1)
        # Approximate the attached clean lift curve and distribute
        # remaining static load across the supporting main springs.
        fraction = np.clip((np.rad2deg(alpha) + 3.8) / 16.0, 0.0, 1.0)
        lift = (
            (1.17 / 1.225)
            * (speed / (62.0 * 0.44704)) ** 2
            * fraction
            * (2200.0 * 0.45359237 / 800.0)
        )
        share = np.clip(1.0 - lift, 0.06, 0.65) / np.maximum(1, self.support.sum(1))
        travel = 800.0 * 9.81 * share / 72000.0
        err = -travel[:, None] - gap
        # The nominal free spring is uncertain by several millimetres.
        weight = self.support / 0.0025**2
        jac = np.stack(
            [(self.height(q + v) - gap) * 1.0e5 for v in np.eye(6) * 1.0e-5], axis=2
        )
        return (jac.transpose(0, 2, 1) * weight[:, None, :]) @ np.concatenate(
            (jac, err[:, :, None]), axis=2
        )


def sky_depth(seed, surface):
    # Slant range of the surveyed horizon by azimuth. Smooth across
    # several angular samples because the Lucas–Kanade patch covers
    # more than one direction on the regional elevation field.
    angles = np.arange(-0.68, 0.78, 0.013)
    radii = [
        np.linalg.norm(surface.horizon(q, angles) - q[:3], axis=1) for q in seed[::30]
    ]
    inverse = gaussian_filter1d(1.0 / np.asarray(radii), 1.25, axis=1)
    print(
        "Terrain horizon p10, p50, p90 m", np.percentile(radii, [10, 50, 90]).round(1)
    )

    def model(q, k, azimuth):
        # Near touchdown trees and structures at airfield scale
        # interrupt the ridge. Retain the old near-field prior.
        visible = np.clip((q[k, 2] - 6.0) / 11.0, 0.0, 1.0)
        inverse_range = map_coordinates(
            inverse, [k / 30.0, (azimuth - angles[0]) / 0.013], order=1, mode="nearest"
        )
        return (1.0 - visible) / 920.0 + visible * inverse_range

    return model


def site_blocks(q, name, rows):
    """Residual along one image normal. Rows are from sightmarks.py."""
    k = rows[:, 0].astype(int)
    points, normal = rows[:, 1:4], rows[:, 6:8].copy()
    if name == "ridge":
        normal[:, 0] = np.tan(q[k, 5])
    uv = project(q, k, points)
    shift = rows[:, 8] - dot(normal, uv - rows[:, 4:6])
    sigma = 7.0 if name == "ridge" else 5.0
    w = rows[:, 9] / (1.0 + (shift / sigma) ** 2)
    if name != "ridge":
        limit = 46.0 if name == "taxi" else 34.0
        w /= np.maximum(1.0, np.bincount(k, w)[k] / limit)
    jac = rollout.jacobian(q, points, normal, k)
    blocks = np.zeros((len(q), 6, 7))
    np.add.at(
        blocks,
        k,
        w[:, None, None] * jac[:, :, None] * np.column_stack((jac, shift))[:, None, :],
    )
    return blocks, shift


def split(directory, base, surface):
    checks = Path(__file__).parent / "checks"
    reserved = [checks / "shelter.csv", checks / "localizer.csv"]
    points = sightlines.reserve(np.load(directory / "observations.npy"), reserved)
    valid = (points[:, 0].astype(int) * 379 % 17) < 3
    sites = np.load(directory / "sites.npz")

    def partition(test):
        bundle = Bundle(base, points[valid == test], surface)
        contours = {name: rows[rows[:, -1] == test] for name, rows in sites.items()}
        return bundle, contours

    return partition(False), partition(True), reserved


def solve(seed, surface, frames, mask, training, skies, ridge_range):
    q = seed[:, :6].copy()
    gear = Gear(seed, surface)
    prior = Prior(seed, gear)
    bundle, sites = training
    paint = surface.outline()
    count = np.count_nonzero(q[:, 1] < 115.0)
    centre = surface.terrain(np.array([[0.15, 242.79]]))
    # Preserve the threshold bearing found by the full pattern search
    # in rollout.py. Remeasure the shoulders of both large paint groups.
    guide = rollout.station_targets(q[:count], frames, surface)
    anchors = (centre, rollout.transform(q[:count], centre)[0], np.ones(count), guide)
    strengths = {"ridge": 0.95, "taxi": 0.29, "fence": 0.85}
    for i, window in enumerate((9.0, 8.0, 7.0, 6.0, 5.0)):
        regular, rhs = prior.linear(q)
        data, delta = bundle.linear(q, max(1.0, 2.4 * 0.68**i))
        sky, angle = skytrack.sky_terms(q, skies, ridge_range)
        blocks = rollout.edges(q, frames, paint, mask, window)
        blocks[:count] += rollout.anchor_blocks(q, anchors)
        # As trees hide the ridge, rely more on nearby paint and
        # verges. Taper the extra weight before spring compression.
        low = np.clip((16.0 - q[:, 2]) / 11.0, 0.0, 1.0)
        clear = np.clip((gear.height(q).min(1) - 0.05) / 0.6, 0.0, 1.0)
        blocks *= (1.0 + 2.0 * low * clear)[:, None, None]
        for name, rows in sites.items():
            blocks += strengths[name] * site_blocks(q, name, rows)[0]
        blocks += gear.blocks(q)
        matrix = 0.8 * regular + 1.65 * data + 10.0 * sky + block_diag(blocks[:, :, :6])
        target = 0.8 * rhs + 1.65 * delta + 10.0 * angle + blocks[:, :, 6].ravel()
        update = spsolve(matrix, target, permc_spec="NATURAL").reshape(len(q), 6)
        q += update
        print(
            "pass",
            i + 1,
            "max step in m, rad",
            np.max(abs(update), axis=0).round(6),
            flush=True,
        )
    if (
        not np.isfinite(q).all()
        or np.any(np.diff(q[:, 1]) <= 0.0)
        or np.min(gear.height(q)) < -0.15
    ):
        raise ValueError("Invalid trajectory")
    return q


def report(q, test, reserved, skies, ridge_range):
    def stats(name, errors):
        a = np.percentile(abs(errors), [50, 90, 99], axis=0)
        print(name, len(errors), "p50, p90, p99", a.round(3).tolist())

    for path in reserved:
        obs = np.asarray(list(sightlines.landmarks([path])))
        uv = project(q, obs[:, 0].astype(int), obs[:, 1:4])
        stats(path.stem, obs[:, 4:] - 0.5 - uv)
    bundle, sites = test
    for name, rows in sites.items():
        stats(name, site_blocks(q, name, rows)[1])
    stats("feature reprojection", bundle.linear(q, 1.0, True)[0])
    for gap, pairs in skies.items():
        print("gap", gap, "frames, original and terrain-informed inverse range")
        skytrack.report(q, pairs)
        skytrack.report(q, pairs, ridge_range)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("luma", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("seed", type=Path)
    parser.add_argument("cache", type=Path)
    parser.add_argument("fitted", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    seed = skytrack.read(args.seed)
    surface = Airfield()
    ridge_range = sky_depth(seed, surface)
    train, test, checks = split(args.cache, seed[:, :6], surface)
    if not args.check:
        skies = [np.load(args.cache / f"sky{gap}.npy") for gap in (1, 4, 19, 37)]
        result = seed.copy()
        result[:, :6] = solve(
            seed,
            surface,
            sightlines.Frames(args.luma),
            skytrack.exclusion(args.mask),
            train,
            skies,
            ridge_range,
        )
        result.astype("<f4").tofile(args.fitted)
    fitted = skytrack.read(args.fitted)
    if not np.array_equal(fitted[:, 6:], seed[:, 6:]):
        raise ValueError("Cabin or shaft measurements changed")
    validation = {gap: np.load(args.cache / f"sky{gap}.npy") for gap in (7, 13, 29)}
    for label, q in (("seed", seed), ("fitted", fitted)):
        print(label)
        report(q[:, :6], test, checks, validation, ridge_range)
