"""Refine eye pose, physical bearings and rotor timing on the original AA-5 track."""

import argparse
from pathlib import Path

import cabin
import eye_solve as eye
import eye_survey as survey
import numpy as np
from scipy import sparse
from scipy.interpolate import BSpline
from scipy.sparse.linalg import spsolve
from scipy.spatial.transform import Rotation

EDGES = {**survey.EDGES, "case": 0.16, "shelf": 0.36}
DECK = ("aerial", "receiver", "lead", "stud")

# Relative measurement weight, robust scale, prior on a change of
# projected bearing, static bearing sigma (px) and relative depth sigma.
# Keep the screw / rail bearing prior separate and active even off screen.
WEIGHTS = {
    "fastener": (3, 1, 0, 2, 0.06),
    "rail": (1.5, 1, 0, 2, 0.06),
    "wire": (1, 1, 0, 2, 0.06),
    "third": (1, 1, 0, 2, 0.06),
    "compass": (3, 1.5, 0.35, 2, 0.1),
    "case": (8, 1, 0.1, 2, 0.1),
    "seal": (12, 1, 1.04, 0.24, 0.0035),
    "flange": (12, 1, 1.04, 0.24, 0.0035),
    "side": (3, 1.5, 0.2, 0.24, 0.0035),
    "joint": (6, 1, 0.12, 0.42, 0.014),
    "crest": (0.8, 1.5, 0.12, 1.4, 0.009),
    "shelf": (1.5, 1, 0, 1, 0.012),
    **dict.fromkeys(DECK, (12, 2, 0, 2, 0.055)),
}


def landmarks(view):
    # The compass rim and corners share a depth adjustment, with a
    # small allowance for different parts of the metal case.
    _, _, _, xy, z = np.array([WEIGHTS[k] for k in view.parts]).T
    selected = np.flatnonzero(np.isin(view.parts, ["case", "compass"]))
    count = len(selected)
    z[selected] *= np.sqrt(count)
    penalty = sparse.diags(np.c_[xy, xy, z].ravel() ** -2)
    depths = sparse.csr_matrix(
        (np.ones(count), (np.arange(count), 3 * selected + 2)),
        shape=(count, penalty.shape[0]),
    )
    difference = depths - sparse.csr_matrix(np.tile(depths.mean(axis=0), (count, 1)))
    return penalty + (difference.T @ difference) / 0.008**2


def anchors(view):
    seed = view.seed
    n = len(seed)
    p = view.xyz[np.isin(view.parts, ["fastener", "rail"])]
    r = Rotation.from_rotvec(seed[:, 6:9]).as_matrix()
    x = (r @ p.T).transpose(0, 2, 1) + seed[:, None, 9:12]
    x = x.repeat(2, axis=1)
    d = np.tile(np.eye(2), (n, len(p), 1)) * survey.F / x[:, :, 2:]
    g = np.concatenate(
        (d, -np.sum(d * x[:, :, :2], axis=2, keepdims=True) / x[:, :, 2:]), axis=2
    )
    J = np.concatenate([np.cross(x, g), g], axis=2) * 0.001
    K = eye.blocks(J.reshape(-1, 6), np.repeat(np.arange(n), x.shape[1]), n)
    return K.T @ K


def timing(n):
    # Phase and both effective scan gradients are in radians. Fit a
    # smoother correction to the original high-frequency scan estimate.
    knots = np.arange(-9, n + 12, 3)
    B = sparse.kron(
        BSpline.design_matrix(np.arange(n), knots, 3), sparse.eye(3), format="csr"
    )
    R = sparse.diags(np.tile([0.0, 200.0, 200.0], n))
    for coefficients, sigma in [
        ([1], [0.05, 0.11, 0.12]),
        ([-1, 1], [0.01, 0.016, 0.018]),
        ([1, -2, 1], [0.002, 0.005, 0.005]),
    ]:
        d = sparse.diags(
            coefficients,
            np.arange(len(coefficients)),
            shape=(n - len(coefficients) + 1, n),
            dtype=float,
        )
        R += sparse.kron(d.T @ d, sparse.diags(np.array(sigma) ** -2))
    return B, R


def rotor(data):
    seed = data["seed"]
    base = eye.blade(data, seed)
    pose = []
    scan = []
    for d in np.eye(6):
        moved = eye.change(seed, np.tile(d * 0.001, (len(seed), 1)))
        pose.append((base - eye.blade(data, moved)) * 1000)
    for d in np.eye(3):
        moved = seed.copy()
        moved[:, 12:15] += d * 1e-6
        scan.append((base - eye.blade(data, moved)) * 1e6)
    return base, np.column_stack(pose), np.column_stack(scan)


def sample(data):
    # Limit correlation between adjacent profiles. Keep every corner and
    # the complete set of normals for evaluation.
    reduced = data.copy()
    for name in EDGES:
        reduced[name] = data[name][::2]
        for suffix in ("_normal", "_edge"):
            reduced[name + suffix] = data[name + suffix][:, ::2]
    return eye.Cabin(reduced, EDGES)


def fit(data, training):
    view = sample(data)
    seed = view.seed
    n = len(seed)
    p, shape = view.geometry(seed)
    error, j, k = rotor(data)
    frames = np.r_[data["blade"], data["tips"]]
    t = np.r_[view.t, frames]
    H = eye.blocks(np.vstack([p, j]), t, n)
    A = sparse.hstack(
        [H, sparse.block_diag((shape, eye.blocks(k, frames, n)))], format="csr"
    )
    y = np.r_[view.y, error]

    mass, width, confidence, _, _ = np.array([WEIGHTS[name] for name in view.names]).T
    group = view.group
    a, b = len(data["blade"]), len(data["tips"])
    mass = (
        np.r_[mass[group] * np.sqrt(view.mass), np.full(a, 0.25), np.full(b, 0.35)]
        * training[t]
    )
    width = np.r_[width[group], np.ones(a), np.full(b, 5.0)] * 1.5
    alpha = np.r_[np.where(np.isin(view.labels, DECK), 0.5, 1.0), np.ones(a + b)]

    B, R = eye.motion(n, step=10)
    gauge = np.zeros(6 * n)
    gauge[6 * cabin.base : 6 * (cabin.base + 1)] = 1.0
    prior = np.r_[confidence[group], np.zeros(a + b)] * training[t]
    R += sparse.diags(gauge) + 10 * anchors(view) + H.T @ H.multiply(prior[:, None])
    Q = landmarks(view)
    T, L = timing(n)
    basis = sparse.block_diag((B, sparse.eye(Q.shape[1]), T), format="csr")
    penalty = sparse.block_diag((B.T @ R @ B, Q, T.T @ L @ T), format="csr")

    # Give larger errors more influence on the deck. A Cauchy weight
    # there rejects some of the real parallax during the bank.
    use = mass > 0
    A, y = A[use], y[use]
    r = y
    for scale in [9.0, 4.0, 2.0, 1.3, 1.0, 1.0]:
        w = mass[use] / (1 + (r / width[use] / scale) ** 2) ** alpha[use]
        W = A.T.multiply(w).tocsr()
        normal = basis.T @ (W @ A) @ basis + penalty
        x = basis @ spsolve(normal, basis.T @ (W @ y))
        r = y - A @ x
    out = eye.change(seed, x[: 6 * n].reshape(-1, 6))
    out[:, 12:15] += x[-3 * n :].reshape(-1, 3)
    out[:, 15] += np.gradient(out[:, 12] - seed[:, 12]) * 30
    if not np.all(np.isfinite(out)) or np.max(abs(out[:, 9:12])) > 0.09:
        raise ValueError("Invalid motion")
    return out.astype("<f4")


def inspect_holdouts(name, frames, blocks, rows):
    # The pooled rows are in fold order, with time preserved in each fold.
    t = frames[np.argsort(blocks[frames], kind="stable")]
    error = np.stack(rows)
    if name == "blade":
        # A few radii on a barely visible tip give an unstable line average.
        count = np.bincount(t)
        selected = np.flatnonzero(count >= 12)
        error = np.stack(
            [np.bincount(t, weights=e)[selected] / count[selected] for e in error]
        )
        t = selected
    for label, metric in (("increase", error[1] - error[0]), ("absolute", error[1])):
        j = np.argmax(metric)
        print(name, label, "frame", t[j], "fold", blocks[t[j]], error[:, j].round(3))


def run(args):
    with np.load(args.cache) as archive:
        original = dict(archive)
    with np.load(args.wide) as archive, np.load(args.edges) as edges:
        if not np.array_equal(original["points"], archive["points"]):
            raise ValueError("Mismatched reference bearings")
        data = {**original, "observed": archive["observed"], **edges}
    blocks = np.arange(cabin.N) // 30 % 3
    if args.export:
        out = fit(data, np.ones(cabin.N, dtype=bool))
        if not np.array_equal(out[:, :6], original["seed"][:, :6]):
            raise ValueError("World path changed")
        out.tofile(args.export)
        return
    base = eye.Cabin(original)
    view = eye.Cabin(data, EDGES)
    deck = np.isin(view.labels, DECK) & (view.norm[:, 0] == 1)
    subsets = {"deck X": deck, "turn X": deck & (view.t >= 60) & (view.t < 210)}
    records = []
    for fold in range(3):
        train = blocks != fold
        old = eye.fit(base, original, train).astype("<f4")
        new = fit(data, train)
        if args.fold_tracks:
            # Each film must follow one continuous track, including its
            # warm-up period. Evaluate only the omitted whole seconds.
            args.fold_tracks.mkdir(exist_ok=True, parents=True)
            old.tofile(args.fold_tracks / f"narrow-{fold}.track")
            new.tofile(args.fold_tracks / f"joint-{fold}.track")
        records.append(
            tuple(
                eye.score(
                    data,
                    view,
                    new.astype(float),
                    train,
                    baseline=old.astype(float),
                    subsets=subsets,
                )
            )
        )
    print("Three held groups of whole seconds. Narrow fit and joint fit, median / p90")
    for name in records[0][0]:
        rows = [np.concatenate([pair[j][name] for pair in records]) for j in (0, 1)]
        print(name, len(rows[0]), *[np.percentile(x, [50, 90]).round(3) for x in rows])
        if name == "blade":
            inspect_holdouts(name, data["blade"], blocks, rows)
        elif name == "fastener":
            times = view.t[view.labels == name][::2]
            inspect_holdouts(name, times, blocks, rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("cache", "wide", "edges"):
        parser.add_argument(key, type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--fold-tracks",
        type=Path,
        help="Directory for paired continuous holdout tracks",
    )
    mode.add_argument(
        "--export", type=Path, help="Fit all frames and write a staged track"
    )
    run(parser.parse_args())
