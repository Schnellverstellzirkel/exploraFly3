"""Test explanations of the lower cabin's lateral parallax. Offline diagnostics only."""

import argparse
from pathlib import Path

import cabin
import eye_solve
import eye_survey as survey
import numpy as np
import sightfit
import sightmarks
import skytrack
from scipy import sparse
from scipy.ndimage import gaussian_filter1d
from scipy.sparse.linalg import spsolve
from scipy.spatial.transform import Rotation


def optics(pixel, normal):
    # Derivative in pixels at a 960 px radius. Horizontal and vertical
    # scale, centre, skew, radial, tangential and thin-prism coefficients.
    x, y = ((pixel - survey.C) / 960).T
    u, v = normal.T
    r = x * x + y * y
    m = x * u + y * v
    return np.column_stack(
        (
            u * x,
            v * y,
            u,
            v,
            u * y,
            m * r,
            m * r * r,
            u * r + 2 * x * m,
            v * r + 2 * y * m,
            u * r,
            v * r,
            u * r * r,
            v * r * r,
        )
    )


def ground(track, samples):
    # One long baseline per complete track. Evaluate the epipolar
    # constraint in native pixels without assigning a depth to the point.
    _, first, count = np.unique(samples[:, 0], return_index=True, return_counts=True)
    view = skytrack.view(track)

    def end(k):
        t = samples[k, 1].astype(int)
        xy = samples[k, 2:4]
        uv = xy - sightmarks.rolling(xy, samples[k - 1, 2:4])
        r = view[t]
        ray = np.einsum("nij,nj->ni", r, skytrack.rays(uv))
        return uv + 0.5, r, ray, track[t, :3]

    start = first[count >= 12] + 1
    p, r, u, o = end(start)
    q, t, v, c = end(start + count[count >= 12] - 2)

    def gradient(normal, rotation):
        m = np.einsum("ni,nij->nj", normal, rotation)
        return m[:, [0, 2]] * [1.0, -1.0] / survey.F

    h = c - o
    normal = np.cross(v, h)
    a = gradient(normal, r)
    b = gradient(np.cross(h, u), t)
    size = np.sqrt(((a * a + b * b) * 0.5).sum(axis=1))
    return (normal * u).sum(axis=1) / size, (optics(p, a) + optics(q, b)) / size[
        :, None
    ]


def loads(track):
    # Rate-independent, linear compliance in response to specific force.
    # This tests a whole instrument deck moving relative to the upper cabin.
    p = sightfit.body(track[:, :6], track)
    r = Rotation.from_euler("ZXY", p[:, 3:6] * [-1, 1, 1])
    v = np.gradient(p[:, :3], axis=0) * 30
    a = gaussian_filter1d(np.gradient(v, axis=0) * 30, 4, axis=0, mode="nearest")
    a[:12] = a[12]
    a[-12:] = a[-13]
    return r.inv().apply(a / 9.81 + [0, 0, 1.0]) - [0.0, 0.0, 1.0]


class Check:
    def __init__(self, data):
        view = eye_solve.Cabin(data)
        track = view.seed
        pose, shape = view.geometry(track)
        active = view.point < len(data["points"])
        pose = pose[active]
        self.shape = shape[active, : 3 * len(data["points"])]
        self.target = view.y[active]
        self.t = t = view.t[active]
        self.names = view.labels[active]
        self.lower = np.isin(self.names, ["aerial", "receiver", "lead", "stud"])
        self.x = view.norm[active, 0] == 1
        self.turn = (t >= 60) & (t < 210)
        p = view.xyz[view.point[active]]
        r = Rotation.from_rotvec(track[:, 6:9]).as_matrix()

        def project(k):
            return cabin.image(np.einsum("nij,nj->ni", r[k], p) + track[k, 9:12])

        pixel = project(t)
        normal = view.norm[active]
        bearing = np.column_stack([self.shape[:, j::3].sum(axis=1).A1 for j in (0, 1)])
        self.lens = optics(pixel, normal) - optics(cabin.image(p), bearing)
        u, v = ((pixel - survey.C) / survey.F).T
        speed = (pixel - project(np.maximum(0, t - 1))) * 30
        dt = 0.01281 / np.sqrt(1 + (2 / 3) * (u * u + v * v))
        along = (normal * speed).sum(axis=1) * dt
        self.readout = np.column_stack((-u * along, v * along, along))

        # In cabin axes the assumed centre of compliance is just above
        # the instrument panel. All components can respond to each load.
        g = np.einsum("ni,nij->nj", pose[:, 3:], r[t])
        deck = np.column_stack([np.cross(p - [0.15, 0.25, 1.0], g), g])
        self.flex = (deck[:, :, None] * loads(track)[t, None, :]).reshape(
            len(g), -1
        ) * self.lower[:, None]
        # One constant matrix for the shot. Test head orientation and
        # translation as predictors of a small rigid pose error.
        head = track[t, None, 6:12]
        self.head = (pose[:, :, None] * head).reshape(len(g), -1)
        # Reframing by translation and isotropic enlargement of the crop,
        # without the distance dependence of a translated camera.
        crop = np.column_stack((normal, u * normal[:, 0] + v * normal[:, 1]))
        self.crop = (crop[:, :, None] * head).reshape(len(g), -1)

    def models(self):
        spread = np.array(
            [
                60.0,
                60.0,
                90.0,
                90.0,
                40.0,
                25.0,
                15.0,
                12.0,
                12.0,
                30.0,
                30.0,
                10.0,
                10.0,
            ]
        )
        yield "rigid", self.lens[:, :0], spread[:0]
        yield "scan", self.readout, np.full(3, 1 / np.sqrt(2))
        yield "aspect", self.lens[:, :2], spread[:2]
        yield "pinhole", self.lens[:, :5], spread[:5]
        yield "lens", self.lens, spread
        yield "deck", self.flex, np.full(18, 5.0)
        yield "soft deck", self.flex, np.full(18, 120.0)
        motion = np.tile([50.0] * 3 + [200.0] * 3, 3)
        yield "crop", self.crop, motion
        yield "rotation", self.head[:, :18], motion
        yield "translation", self.head[:, 18:], motion
        yield "pose", self.head, np.tile(motion, 2)

    def fit(self, columns, sigma, train):
        a = sparse.hstack([self.shape, sparse.csr_matrix(columns)], format="csr")
        geometry = np.tile([0.03, 0.03, 1 / 0.09**2], self.shape.shape[1] // 3)
        prior = sparse.diags(np.r_[geometry, 1 / sigma**2])
        mass = np.where(self.names == "compass", 0.2, 1.0) * train
        width = np.where(self.lower, 2.0, 1.0)
        r = self.target
        for s in [8.0, 4.0, 2.0, 1.5, 1.0]:
            w = mass / np.sqrt(1 + (r / (s * width)) ** 2)
            wt = a.T.multiply(w).tocsr()
            x = spsolve(wt @ a + prior, wt @ self.target)
            r = self.target - a @ x
        return r, x[self.shape.shape[1] :]

    def report(self, world=None):
        def stats(r):
            return np.percentile(abs(r), [50, 90]).round(3)

        use = self.lower & self.x
        print("Lower turn samples", np.sum(use & self.turn))
        print(
            "Median / p90 absolute pixel errors on held whole seconds, then the held turn"
        )
        for label, columns, sigma in self.models():
            r = np.empty_like(self.target)
            estimates = []
            for fold in range(3):
                train = self.t // 30 % 3 != fold
                y, x = self.fit(columns, sigma, train)
                r[~train] = y[~train]
                estimates.append(x)
            omitted, _ = self.fit(columns, sigma, ~self.turn)
            print(
                label,
                "lower x",
                stats(r[use]),
                "turn x",
                stats(r[use & self.turn]),
                "upper",
                stats(r[~self.lower]),
                "omitted",
                stats(omitted[use & self.turn]),
            )
            if world is not None and label in ("rigid", "aspect", "pinhole", "lens"):
                error, jac = world
                optic = np.median(estimates, axis=0)
                print(
                    len(error),
                    "world pairs",
                    stats(error - jac[:, : len(optic)] @ optic),
                )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path, help="Initial eye_solve survey archive")
    parser.add_argument("wide", type=Path, help="Wider search archive")
    parser.add_argument(
        "--movie", type=Path, help="Measure the wide archive from the source"
    )
    parser.add_argument("--world", type=Path, help="Optional sightlines.py tracks")
    args = parser.parse_args()
    with np.load(args.cache) as archive:
        data = dict(archive)
    if args.movie:
        np.savez(args.wide, **survey.observe(args.movie, data["seed"], None, radius=42))
    with np.load(args.wide) as wide:
        if not np.array_equal(data["points"], wide["points"]):
            raise ValueError("The two surveys have different reference points")
        data["observed"] = wide["observed"]
    print("Stationary patches", np.isfinite(data["observed"][..., 0]).sum())
    world = ground(data["seed"], np.load(args.world)) if args.world else None
    Check(data).report(world)
