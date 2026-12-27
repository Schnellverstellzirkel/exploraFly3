"""Calibrate both contours of an extruded strip in one bundle adjustment.

Calibration uses points on the same pair of splines as the engine. A
displacement affecting the whole section and a change of section width
have different distributions over physical arc length.
"""

from copy import copy

import cabin
import contours
import numpy as np
from rigsolve import Profile, solve
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation


def modes(a, b):
    # Whiten two Matérn-3/2 fields on nonuniform knots. Discard nearly
    # null modes of each covariance before forming the Schur system.
    centre = 0.5 * (a + b)
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(centre, axis=0), axis=1))]
    dist = np.abs(length[:, None] - length[None, :])
    for name, radius, amplitude, sign in [
        ("form", 0.185, 0.1, 1.0),
        ("thickness", 0.125, 0.012, -1.0),
    ]:
        q = np.sqrt(3.0) * dist / radius
        energy, vectors = np.linalg.eigh((1 + q) * np.exp(-q))
        for j in np.flatnonzero(energy > 0.018):
            w = vectors[:, j] * np.sqrt(energy[j]) * amplitude
            yield f"{name}{j}", (w, sign * w)


def contact(frames, k, q, n, sign):
    offsets = np.arange(-44.0, 45.0)
    f, _ = contours.scan(frames, q, n, offsets)
    response = sign * gaussian_filter1d(f, 1.9, order=1, axis=-1)
    response *= np.exp(-0.4 * (offsets / 24.0) ** 2)
    d, b = contours.peak(response, offsets[0])
    p = q + n * d[..., None]
    ok = (b * 6 > 35) & contours.unmasked(k[:, None], p)
    return [(p, np.where(ok, np.clip(b * 6 / 65, 0.0, 1.0), 0.0))]


def view(pose, xyz):
    rotation = Rotation.from_rotvec(pose[:, :3]).as_matrix()
    r = (rotation @ xyz.T).transpose(0, 2, 1) + pose[:, None, 3:]
    return cabin.K[:2, 2] + cabin.K[0, 0] * r[:, :, :2] / r[:, :, 2:]


def survey(frames, controls, priors, pilot, layout, check=False):
    keys = ("seal", "flange")
    indices = [next(i for i, c in enumerate(controls) if c.name == name) for name in keys]
    profile = [controls[i].shape(layout)[0] for i in indices]
    fields = dict(modes(*profile))
    priors.update(dict.fromkeys(fields, 16.0))
    gauges = []
    for j, i in enumerate(indices):
        c = controls[i]
        xyz = profile[j]
        b = c.basis[::2]
        uv = view(pilot, b @ xyz)
        motion = cabin.rolling_offset(uv)
        ((n, pos, mass),) = contours.edges(frames, uv + motion, contact, 1 if j == 0 else -1)
        # Approaching the latch and cable clamp, the silhouettes overlap.
        # Taper before handing off to the hardware observations.
        lateral = b @ (0.5 * (profile[0] + profile[1]))[:, 0]
        mass *= np.clip((0.158 - lateral) / 0.069, 0.0, 1.0)
        gauge = xyz[:, :2] / xyz[:, 2:]
        direction = np.gradient(gauge, axis=0)[:, ::-1] * [-1.0, 1.0]
        shift = (
            direction
            / np.linalg.norm(direction, axis=1, keepdims=True)
            * xyz[:, 2:]
            / cabin.K[0, 0]
        )
        controls[i] = Profile(
            c.name,
            xyz,
            {key: w[j] for key, w in fields.items()},
            n,
            np.sum((pos - motion) * n, axis=2),
            mass * 0.83,
            3.2,
            b,
            np.column_stack((shift, np.zeros(len(shift)))),
        )
        gauges.append((i, n, pos, mass, uv + motion))

    # Retain the anchors in both image directions. A very dense
    # one-dimensional contour otherwise takes over the motion estimate,
    # especially in frames where the fasteners disappear from view.
    for i, c in enumerate(controls):
        if i not in indices:
            c.mass = c.mass * (2.6 if c.basis is None else 1.6)

    def estimate(group):
        return solve(cabin.K, pilot, group, priors, cabin.base, stiffness=13, iterations=12)

    if check:
        # The coarse solution and all other features are common. Remove
        # synchronized 0.8 s intervals from BOTH contour refinements.
        trial = controls.copy()
        for i in indices:
            c = trial[i] = copy(controls[i])
            c.mass = c.mass * (c.frame % 90 >= 24)
        pose, model = estimate(trial)
        for i, n, pos, mass, old in gauges:
            c = trial[i]
            p = view(pose, c.basis @ c.shape(model)[0])
            mask = (mass > 0) & (np.arange(len(n))[:, None] % 90 < 24)
            for label, valid in [("port", mask & (lateral < -0.16)), ("full", mask)]:

                def errors(q, pos=pos, n=n, valid=valid):
                    d = abs(np.sum((q - pos) * n, axis=2)[valid])
                    return np.r_[np.mean(d), np.percentile(d, [50, 90, 99])].round(3)

                print(
                    c.name,
                    label,
                    valid.sum(),
                    "excluded runs mean/p50/p90/p99 px",
                    errors(old),
                    "to",
                    errors(p + cabin.rolling_offset(p)),
                )
    return estimate(controls)
