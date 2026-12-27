"""Offline rigid-camera bundle adjustment with shared parametric profiles.

Camera coordinates are right, down and forward. Image coordinates start at
the top left *edge* of a pixel. An observation constrains the projection
along a measured normal. Two orthogonal normals give a point constraint.
"""

from dataclasses import dataclass
from itertools import pairwise

import numpy as np
from scipy import sparse
from scipy.linalg import block_diag, solveh_banded
from scipy.spatial.transform import Rotation


def compose(nominal, delta):
    """Apply a left rotation and a camera-space translation to each pose."""
    r = Rotation.from_rotvec(delta[:, :3])
    return np.column_stack(
        (
            (r * Rotation.from_rotvec(nominal[:, :3])).as_rotvec(),
            r.apply(nominal[:, 3:]) + delta[:, 3:],
        )
    )


def linearize(nominal, delta):
    pose = compose(nominal, delta)
    # Left Jacobian of the rotation exponential, with limits at the identity.
    w = delta[:, :3]
    x, y, z = w.T
    zero = np.zeros_like(x)
    cross = np.stack((zero, -z, y, z, zero, -x, -y, x, zero), axis=-1).reshape(-1, 3, 3)
    angle = np.linalg.norm(w, axis=1)[:, None, None]
    a = 0.5 * np.sinc(angle / (2 * np.pi)) ** 2
    b = (1 - np.sinc(angle / np.pi)) / np.maximum(angle**2, 1e-12)
    b = np.where(angle < 1e-4, 1 / 6, b)
    jacobian = np.eye(3) + a * cross + b * (cross @ cross)
    return Rotation.from_rotvec(pose[:, :3]).as_matrix(), pose[:, 3:], jacobian


@dataclass
class Profile:
    """One set of landmarks or a spline observed from multiple poses.

    'weights' maps named reciprocal-depth corrections to per-knot weights.
    'basis' interpolates the knots in 3D. A fitted curve can also move each
    knot along its own transverse direction, in metres per reference pixel.
    """

    name: str
    xyz: np.ndarray
    weights: dict
    normal: np.ndarray
    target: np.ndarray
    confidence: np.ndarray
    width: float
    basis: np.ndarray | None = None
    transverse: np.ndarray | None = None

    def __post_init__(self):
        if self.transverse is not None and self.basis is None:
            raise ValueError("Transverse corrections require an interpolation basis")
        self.frame, self.knot = np.where(self.confidence > 0)
        if not len(self.frame):
            raise ValueError(f"No valid samples on {self.name}")
        where = (self.frame, self.knot)
        self.n = self.normal[where]
        self.data = self.target[where]
        self.mass = self.confidence[where]
        self.factors = np.empty((len(self.xyz), 0))
        if self.weights:
            self.factors = np.column_stack(list(self.weights.values()))

    def bind(self, columns, start):
        self.adjust = slice(start, start + (len(self.xyz) if self.transverse is not None else 0))
        self.depth = [columns[k] for k in self.weights]
        self.indices = list(range(start, self.adjust.stop)) + self.depth
        ident = np.eye(self.adjust.stop - start)
        # Discrete membrane and curvature penalties in station coordinates.
        first = np.diff(ident, axis=0)
        second = np.diff(ident, n=2, axis=0)
        return 9 * ident + 25 * (first.T @ first) + 121 * (second.T @ second)

    def shape(self, layout):
        xyz = self.xyz
        if self.transverse is not None:
            xyz = xyz + self.transverse * layout[self.adjust, None]
        inv = 1 - self.factors @ layout[self.depth]
        if np.any(inv <= 0):
            raise ValueError(f"Unbounded model depth on {self.name}")
        return xyz / inv[:, None], inv

    def derivatives(self, K, camera, delta, layout):
        r, t, left = camera
        a, b = self.frame, self.knot
        v, inv = self.shape(layout)
        xyz = self.basis @ v if self.basis is not None else v
        x = (r @ xyz.T).transpose(0, 2, 1)[a, b] + t[a]
        if np.any(x[:, 2] <= 0):
            raise ValueError(f"Samples behind the camera on {self.name}")
        uv = x[:, :2] / x[:, 2:]
        focal = K.diagonal()[:2]
        diff = self.data - np.sum(self.n * (K[:2, 2] + focal * uv), axis=1)
        g = self.n * focal / x[:, 2:]
        g = np.column_stack((g, -np.sum(g * uv, axis=1)))
        tangent = np.cross(x - delta[a, 3:], g)
        pose = np.column_stack((np.einsum("ni,nij->nj", tangent, left[a]), g))
        shape = []
        if self.basis is not None:
            local = np.einsum("ni,nij->nj", g, r[a])
            if self.transverse is not None:
                shape.append(((local @ self.transverse.T) / inv) * self.basis[b])
            if self.depth:
                # The same per-knot gradients contribute to every correlated
                # mode. Contract them once, then apply the depth basis.
                influence = (local @ (v / inv[:, None]).T) * self.basis[b]
                shape.append(influence @ self.factors)
        elif self.depth:
            # g.x = 0. Only translation makes point depth observable.
            shape.append(-np.sum(g * t[a], axis=1, keepdims=True) * self.factors[b] / inv[b, None])
        return diff, pose, np.column_stack(shape) if shape else np.empty((len(a), 0))


def motion_penalty(n, stiffness, reference):
    # First and second differences act on pose corrections. Keep the
    # original high frequency motion when a feature goes out of sight.
    mat = sparse.csr_matrix((6 * n, 6 * n))
    for scale, stencil, turn, move in [
        (1, [1], 78, 127),
        (stiffness, [-1, 1], 159, 290),
        (stiffness, [1, -2, 1], 520, 730),
    ]:
        derivative = sparse.diags(
            stencil, range(len(stencil)), (n - len(stencil) + 1, n), dtype=float
        )
        metric = sparse.diags([turn**2] * 3 + [move**2] * 3, dtype=float)
        mat = mat + scale**2 * sparse.kron(derivative.T @ derivative, metric)
    # Lower banded layout, two 6-parameter camera blocks of temporal reach.
    band = np.array([np.pad(mat.diagonal(-j), (0, j)) for j in range(13)])
    band[0, 6 * reference : 6 * reference + 6] += 850.0**2
    return band


def eliminate(band, coupled, shape, rhs):
    """Solve a time-banded system coupled to a small dense global model."""
    solved = solveh_banded(band, coupled, lower=True)
    cross = coupled[:, 1:]
    layout = np.linalg.solve(shape - cross.T @ solved[:, 1:], rhs - cross.T @ solved[:, 0])
    return solved[:, 0] - solved[:, 1:] @ layout, layout


def solve(K, nominal, profiles, penalties, reference, stiffness=1.2, iterations=10):
    """Eliminate the time-banded pose system before the small dense layout."""
    n = len(nominal)
    pose_prior = motion_penalty(n, stiffness, reference)
    columns = {name: i for i, name in enumerate(penalties)}
    shape_prior = np.diag(np.square(list(penalties.values())))
    for curve in profiles:
        shape_prior = block_diag(shape_prior, curve.bind(columns, len(shape_prior)))
    delta = np.zeros_like(nominal, dtype=float)
    layout = np.zeros(len(shape_prior))
    for it in range(iterations):
        camera = linearize(nominal, delta)
        pose = pose_prior.copy()
        coupled = np.zeros((6 * n, 1 + len(layout)))
        shape = shape_prior.copy()
        rhs = np.zeros_like(layout)
        # Start with a broad Cauchy influence function and anneal to the
        # measurement scale as the large-parallax surfaces fall into place.
        variance = max(1.0, 0.51**it * 19.0)
        for curve in profiles:
            diff, J, B = curve.derivatives(K, camera, delta, layout)
            weight = curve.mass / (1 + diff**2 / (curve.width**2 * variance))
            frame = curve.frame
            idx = curve.indices
            target = diff + np.einsum("nk,nk->n", J, delta[frame]) + B @ layout[idx]
            for u in range(6):
                g = weight * J[:, u]
                coupled[u::6, 0] += np.bincount(frame, g * target, minlength=n)
                for v in range(u + 1):
                    pose[u - v, v::6] += np.bincount(frame, g * J[:, v], minlength=n)
            if not idx:
                continue
            block = B * weight[:, None]
            shape[np.ix_(idx, idx)] += B.T @ block
            rhs[idx] += block.T @ target
            # The rows are in time order. Each observation touches exactly
            # one pose. Form JᵀWB without ever allocating a dense J.
            cross = np.zeros((6 * n, len(idx)))
            cuts = np.r_[0, np.flatnonzero(np.diff(frame)) + 1, len(frame)]
            for lo, hi in pairwise(cuts):
                row = 6 * frame[lo]
                cross[row : row + 6] = J[lo:hi].T @ block[lo:hi]
            coupled[:, 1:][:, idx] += cross
        correction, layout = eliminate(pose, coupled, shape, rhs)
        delta = correction.reshape(n, 6)
    return compose(nominal, delta), layout
