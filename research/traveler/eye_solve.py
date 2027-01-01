"""Refine the physical eye-to-cabin transform on a fixed world trajectory.

The camera convention throughout is right, down, forward. Only six motion
channels can change. No change of focus, angular readout or propeller timing.
"""

import argparse
from pathlib import Path

import cabin
import eye_survey as survey
import numpy as np
import rigsolve
import rotor_scan
from scipy import sparse
from scipy.interpolate import BSpline
from scipy.sparse.linalg import spsolve
from scipy.spatial.transform import Rotation

# Freeze the shaft datum from shaders/traveler_axis.inc in survey coordinates.
AXIS = np.array([-0.0845251, -0.0021412, 0.9964191])
OLD = rotor_scan.unit(rotor_scan.AXIS)
SHAFT = np.r_[
    np.array([0.1393877, 0.6261292, 2.2491170]) - rotor_scan.HUB,
    (AXIS * OLD[2] / AXIS[2] - OLD)[:2],
    -2.7919,
    17.1862,
]


def observations(args):
    seed = np.fromfile(args.seed, dtype="<f4").astype(float).reshape(cabin.N, 16)
    knots = dict(survey.sections(args.sections))
    data = survey.observe(args.movie, seed, knots)
    camera = rotor_scan.Camera(seed, knots)

    def source():
        return (y for y, _, _ in survey.frames(args.movie, 118, cabin.N))

    paths = rotor_scan.strips(camera, seed)
    x, _, _, w = rotor_scan.measure(paths, source())
    good = w > 0.25
    tips, ends = rotor_scan.tips(camera, seed, SHAFT, source())
    np.savez(
        args.cache,
        seed=seed,
        **data,
        blade=paths.frame[good],
        centres=paths.peak(x)[good],
        mm=paths.mm_per_pixel[good],
        tips=tips,
        ends=ends,
        bow=knots["seal"],
        nose=knots["crest"],
    )
    print(
        "Stationary patches",
        np.isfinite(data["observed"][..., 0]).sum(),
        "blade centres",
        good.sum(),
        "tips",
        len(tips),
    )


def blade(data, track):
    camera = rotor_scan.Camera(track, {"seal": data["bow"], "crest": data["nose"]})
    d, _ = camera.residual(track, data["blade"], data["centres"], SHAFT, True)
    x, y = camera.hit(data["tips"], data["ends"], SHAFT)
    return np.r_[d / data["mm"], 1000 * (np.hypot(x, y) - 0.926)]


def change(track, x):
    adjusted = track.copy()
    adjusted[:, 6:12] = rigsolve.compose(track[:, 6:12], x * 0.001)
    return adjusted


def patches(data, seed, edges=survey.EDGES):
    points = data["points"]
    offset = data["observed"] - survey.project(seed, points)
    j = 0
    for name, p in survey.CORNERS.items():
        sl = slice(j, j + len(p))
        i, s = np.where(np.isfinite(offset[:, sl, 0]))
        features = np.array(p)[:, 3]
        yield (
            name,
            points[sl],
            i.repeat(2),
            s.repeat(2),
            np.tile(np.eye(2), (len(i), 1)),
            offset[:, sl][i, s].ravel(),
            features,
        )
        j += len(p)
    for name, weight in edges.items():
        e = data[name + "_edge"]
        i, s = np.where(np.isfinite(e))
        yield (
            name,
            data[name],
            i,
            s,
            data[name + "_normal"][i, s],
            e[i, s],
            np.full(len(data[name]), weight),
        )


def blocks(values, which, n):
    # Each row touches one camera or one landmark.
    cols = values.shape[1]
    starts = cols * np.arange(len(which) + 1)
    indices = cols * which[:, None] + np.arange(cols)
    return sparse.csr_matrix(
        (values.ravel(), indices.ravel(), starts), shape=(len(which), cols * n)
    )


class Cabin:
    def __init__(self, data, edges=None):
        self.seed = data["seed"]
        self.edges = survey.EDGES if edges is None else edges
        items = patches(data, self.seed, self.edges)
        names, p, t, j, n, residual, mass = zip(*items, strict=True)
        self.names = names
        self.parts = np.repeat(names, [len(k) for k in p])
        self.group = np.repeat(np.arange(len(names)), [len(k) for k in t])
        self.labels = np.array(names)[self.group]
        self.t = np.concatenate(t)
        self.point = np.concatenate(j) + np.repeat(
            np.r_[0, np.cumsum([len(x) for x in p[:-1]])], [len(k) for k in t]
        )
        self.norm = np.vstack(n)
        self.xyz = np.vstack(p)
        self.y = np.concatenate(residual)
        self.mass = np.concatenate(mass)[self.point]
        self.width = np.where(np.isin(self.labels, list(self.edges)), 1.3, 1.1)

    def geometry(self, track):
        # Linearize a left perturbation in mrad and mm at exposure centre.
        # Each stationary detail can move in transverse bearing and inverse
        # depth. Only its transverse projection is visible under pure rotation.
        r = Rotation.from_rotvec(track[:, 6:9]).as_matrix()
        t = track[self.t, 9:12]
        p = self.xyz[self.point]
        x = np.einsum("nij,nj->ni", r[self.t], p) + t
        g = self.norm * survey.F / x[:, 2:]
        g = np.c_[g, -np.sum(g * x[:, :2], axis=1) / x[:, 2]]
        pose = np.c_[np.cross(x, g), g] * 0.001
        shape = np.column_stack(
            (
                np.einsum("ni,nij->nj", g, r[self.t, :, :2]) * p[:, 2:] / survey.F,
                -np.sum(g * t, axis=1),
            )
        )
        return pose, blocks(shape, self.point, len(self.xyz))

    def error(self, track, training):
        # A new track is evaluated by full projection including the line
        # time. Estimate the unknown static positions on training frames only.
        uv = survey.project(track, self.xyz) - survey.project(self.seed, self.xyz)
        y = self.y - np.sum(self.norm * uv[self.t, self.point], axis=1)
        _, S = self.geometry(track)
        prior = sparse.diags(np.tile([0.02, 0.02, 1 / 0.07**2], len(self.xyz)))
        _, r = robust(S, prior, y, training[self.t], self.width)
        return r


def robust(A, penalty, y, mass, width, basis=None):
    if basis is None:
        basis = sparse.eye(A.shape[1], format="csr")
    r = y
    for scale in [4.0, 1.6, 1.0, 1.0, 1.0]:
        w = mass / (1.0 + (r / (width * scale)) ** 2)
        W = A.T.multiply(w).tocsr()
        normal = basis.T @ (W @ A) @ basis + penalty
        x = basis @ spsolve(normal, basis.T @ (W @ y))
        r = y - A @ x
    return x, r


def motion(n, step=7):
    # Same knot spacing and velocity/acceleration penalties throughout
    # the 31 s recording. Regularize only the correction to the prior.
    knots = np.arange(-3 * step, n + 4 * step, step)
    B = sparse.kron(
        BSpline.design_matrix(np.arange(n), knots, 3), sparse.eye(6), format="csr"
    )
    R = sparse.kron(sparse.eye(n), sparse.diags([1 / 25] * 3 + [1 / 9] * 3))
    for stencil, sigma in [
        ([-1, 1], [0.65] * 3 + [0.5] * 3),
        ([1, -2, 1], [0.075] * 3 + [0.07] * 3),
    ]:
        d = sparse.diags(
            stencil,
            np.arange(len(stencil)),
            shape=(n - len(stencil) + 1, n),
            dtype=float,
        )
        R += sparse.kron(d.T @ d, sparse.diags((3 / np.array(sigma)) ** 2))
    return B, R


def optics(view, training):
    """Check intrinsic changes with camera motion fixed to the prior."""
    seed = view.seed
    t = view.t
    _, S = view.geometry(seed)
    p = view.xyz[view.point]
    r = Rotation.from_rotvec(seed[:, 6:9]).as_matrix()

    def image(k):
        return cabin.image(np.einsum("nij,nj->ni", r[k], p) + seed[k, 9:12])

    def jacobian(uv, n):
        x, y = ((uv - survey.C) / 960).T
        u, v = n.T
        scale = x * u + y * v
        return np.column_stack((scale, x * u - y * v, u, v, scale * (x * x + y * y)))

    # Subtract the matching change of nominal bearing at the reference
    # eye. Otherwise a radial fit mainly measures the old shape prior.
    q = image(t)
    change = q - image(np.maximum(t - 1, 0))
    angular = (q - survey.C) / survey.F
    seconds = (
        -0.01281 * angular[:, 0] / np.sqrt(1 + (2 / 3) * np.sum(angular**2, axis=1))
    )
    row = change * (30 * seconds[:, None])
    read = np.sum(view.norm * row, axis=1) / np.sqrt(1 + np.sum(row**2, axis=1) / 25)
    bearing = np.column_stack([S[:, j::3].sum(axis=1).A1 for j in (0, 1)])
    projection = jacobian(q, view.norm) - jacobian(cabin.image(p), bearing)
    A = sparse.hstack(
        [S, sparse.csr_matrix(np.column_stack((projection, read)))], format="csr"
    )
    sigma = np.array([20.0, 10.0, 10.0, 10.0, 14.0, 0.65])
    prior = sparse.diags(
        np.r_[np.tile([0.03, 0.03, 1 / 0.075**2], len(view.xyz)), 1 / sigma**2]
    )
    lower = np.isin(
        view.labels, ["aerial", "receiver", "lead", "stud", "crest", "joint"]
    )
    print(
        "Fixed trajectory. Focal, aspect, centre X/Y, radial and relative readout changes"
    )
    for label, active in [("upper", ~lower), ("lower", lower), ("both", True)]:
        v, _ = robust(A, prior, view.y, view.mass * training[t] * active, view.width)
        print(label, v[-6:].round(3))


def compatibility(view, pose, blade_rows, data):
    """Minimum first-order RMS change elsewhere to match the joint."""
    joint = view.labels == "joint"
    n = data["joint_edge"].shape[1]
    station = view.point[joint] - view.point[joint].min()
    centre = (station >= n // 3) & (station < 2 * n // 3)
    e = data["joint_edge"] - np.nanmedian(data["joint_edge"], axis=0)

    # Give each family unit mass regardless of spatial sampling density.
    # A time with no visible members supplies no constraint from that family.
    def information(j, t):
        count = np.bincount(t, minlength=cabin.N)
        H = np.zeros((cabin.N, 6, 6))
        np.add.at(H, t, j[:, :, None] * j[:, None, :])
        return H / np.maximum(count, 1)[:, None, None], count > 0

    groups = []
    for names in [("fastener", "rail"), ("seal", "flange"), ("compass",), ("crest",)]:
        use = np.isin(view.labels, names)
        groups.append(information(pose[use], view.t[use]))
    groups.append(information(blade_rows, data["blade"]))
    t = view.t[joint][centre]
    rows = np.zeros((cabin.N, 6))
    np.add.at(rows, t, pose[joint][centre])
    count = np.bincount(t, minlength=cabin.N)
    ok = count >= 6
    g = rows[ok] / count[ok, None]
    d = np.nanmedian(e[ok, n // 3 : 2 * n // 3], axis=1)
    for name, subset in [
        ("overhead", groups[:3]),
        ("including nose and blade", groups),
    ]:
        matrices, visible = zip(*subset, strict=True)
        H = np.sum(matrices, axis=0)[ok] / np.sum(visible, axis=0)[ok, None, None]
        # Minimize x'Hx with g'x = d. This gives a sensitivity in
        # measured pixels, independent of the fit and its robust weights.
        u = np.linalg.solve(H, g[:, :, None])[..., 0]
        cost = abs(d) / np.sqrt(np.sum(u * g, axis=1))
        first = np.flatnonzero(ok) < 30
        print(
            name,
            "first second joint drift, minimum RMS displacement",
            np.median(d[first]).round(2),
            np.median(cost[first]).round(2),
        )


def fit(view, data, training, check=False):
    seed = view.seed
    n = len(seed)
    P, S = view.geometry(seed)
    # Independent angular constraints at the far end of the nose keep
    # a yaw error and a compensating translation from trading places.
    error = blade(data, seed)
    J = []
    for v in np.eye(6):
        displaced = change(seed, np.tile(v * 0.001, (n, 1)))
        J.append((error - blade(data, displaced)) * 1000)
    if check:
        compatibility(view, P, np.column_stack(J)[: len(data["blade"])], data)
    k = np.r_[view.t, data["blade"], data["tips"]]
    scene = blocks(np.vstack((P, np.column_stack(J))), k, n)
    part = sparse.vstack((S, sparse.csr_matrix((len(error), S.shape[1]))))
    A = sparse.hstack((scene, part), format="csr")
    y = np.r_[view.y, error]
    # The compass case is close to the rightmost limit of the video.
    # Its broad highlight gives a less precise corner. Keep its long
    # lever arm while rejecting isolated, badly clipped observations.
    case = view.labels == "compass"
    weight = np.r_[
        view.mass * (1.0 + 2.0 * case),
        np.full(len(data["blade"]), 0.5),
        np.full(len(data["tips"]), 0.5),
    ]
    width = np.r_[
        view.width * (1.0 + case),
        np.ones(len(data["blade"])),
        np.full(len(data["tips"]), 4.0),
    ]
    B, R = motion(n)
    # Preserve the projection of the two strongly calibrated overhead
    # fasteners and the short rail. No residual enters this prior.
    fixed = blocks(P, view.t, n)
    anchor = np.isin(view.labels, ["fastener", "rail"])
    confidence = training[view.t] * (16 * anchor + 0.25 * case)
    R += fixed.T @ fixed.multiply(confidence[:, None])
    Q = sparse.diags(np.tile([0.05, 0.05, 1 / 0.035**2], len(view.xyz)))
    basis = sparse.block_diag((B, sparse.eye(S.shape[1])), format="csr")
    prior = sparse.block_diag((B.T @ R @ B, Q), format="csr")
    x, _ = robust(A, prior, y, weight * training[k], width, basis)
    return change(seed, x[: 6 * n].reshape(-1, 6))


def score(data, view, answer, training, baseline=None, subsets=None):
    test = ~training if not training.all() else training
    for track in (view.seed if baseline is None else baseline, answer):
        r = view.error(track, training)
        table = {}
        for name in view.names:
            selected = (view.labels == name) & test[view.t]
            if name in view.edges:
                table[name] = abs(r[selected])
            else:
                table[name] = np.linalg.norm(r[selected].reshape(-1, 2), axis=1)
        if subsets:
            for name, mask in subsets.items():
                table[name] = abs(r[mask & test[view.t]])
        a = abs(blade(data, track))
        k = len(data["blade"])
        table["blade"] = a[:k][test[data["blade"]]]
        table["tip mm"] = a[k:][test[data["tips"]]]
        yield table


def solve(args):
    with np.load(args.cache) as archive:
        data = dict(archive)
    view = Cabin(data)
    blocks = np.arange(cabin.N) // 30 % 3
    if not args.export:
        optics(view, blocks != 1)
    records = []
    # Rotate which whole seconds are omitted, so the first turn and
    # last steep glance each face the same interpolation test.
    for fold in [-1] if args.export else [0, 1, 2]:
        training = blocks != fold
        answer = fit(view, data, training, check=fold == 0).astype("<f4")
        if not np.all(np.isfinite(answer)) or np.max(abs(answer[:, 9:12])) > 0.09:
            raise ValueError("Invalid cabin correction")
        original = view.seed.astype("<f4")
        if not (
            np.array_equal(answer[:, :6], original[:, :6])
            and np.array_equal(answer[:, 12:], original[:, 12:])
        ):
            raise ValueError("World or rotor trajectory altered")
        records.append(tuple(score(data, view, answer.astype(float), training)))
    for name in records[0][0]:
        before, after = (
            np.concatenate([pair[j][name] for pair in records]) for j in (0, 1)
        )
        print(
            f"{name:12} {len(before):7} samples   median / p90",
            *(np.percentile(x, [50, 90]).round(3) for x in (before, after)),
        )
    if args.export:
        answer.tofile(args.export)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    tasks = parser.add_subparsers(required=True)
    survey_parser = tasks.add_parser("survey")
    survey_parser.set_defaults(run=observations)
    for field in ("movie", "seed", "cache"):
        survey_parser.add_argument(field, type=Path)
    survey_parser.add_argument(
        "--sections", type=Path, default=Path("engine/traveler_sections.inc")
    )
    solver = tasks.add_parser("solve")
    solver.set_defaults(run=solve)
    solver.add_argument("cache", type=Path)
    solver.add_argument(
        "--export", type=Path, help="Fit all frames and write a staged motion track"
    )
    args = parser.parse_args()
    args.run(args)
