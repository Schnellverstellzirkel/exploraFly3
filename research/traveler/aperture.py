"""Reacquire a narrow return and its outer casing independently.

A single shared depth makes these two contours miss different amounts at
large parallax. Use each curve's own transverse direction after the initial
joint solve, and fit both against the same smoothly bending substrate.
"""

import cabin
import contours
import numpy as np
from rigsolve import Profile, solve
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation


def contacts(frames, k, q, n, glass):
    if glass:
        sigma, half, reach = 1.35, 3, 17.0
    else:
        sigma, half, reach = 2.2, 5, 13.0
    offsets = np.arange(-40.0, 50.0, dtype="f")
    samples, coordinates = contours.scan(frames, q, n, offsets)
    f = gaussian_filter1d(samples.astype("f"), sigma, axis=-1)
    left, right = f[:, :, : -2 * half], f[:, :, 2 * half :]
    if glass:
        # Bright plexiglass followed by the dark seal.
        gate = np.clip((left - 134) / 45, 0, 1) * np.clip((167 - right) / 40, 0, 1)
    else:
        # Less contrast across the retaining strip. Suppress the aperture itself.
        gate = (
            np.clip((left - 99) / 42, 0, 1)
            * np.clip((151 - right) / 41, 0, 1)
            * np.clip((200 - left) / 28, 0, 1)
        )
    vis = contours.unmasked(k[:, None, None], coordinates[:, :, half:-half] + 0.5)
    response = (left - right) * gate * np.exp(-0.4 * (offsets[None, None, half:-half] / reach) ** 2)
    amount, weight = contours.peak(np.where(vis, response, 0), offsets[half])
    return [(q + n * amount[..., None], weight)]


def return_fit(data, controls, priors, pilot, pilot_layout, check=False):
    rot = Rotation.from_rotvec(pilot[:, :3]).as_matrix()
    # Four smooth inverse-depth modes over the full turn. Two smaller
    # offsets allow the rim to have a thickness and taper.
    stiffness = 175.0
    priors.update(
        shell=stiffness,
        pitch=2 * stiffness,
        arc=3 * stiffness,
        flat=3 * stiffness,
        lip=6500.0,
        taper=8700.0,
    )
    gauges = []
    for j, c in enumerate(controls):
        if c.name in ("screws", "rail"):
            c.mass *= 1.65
        if c.name not in ("side", "trim"):
            continue
        glass = c.name == "side"
        points, _ = c.shape(pilot_layout)
        curve = c.basis @ points
        p = (rot @ curve.T).transpose(0, 2, 1) + pilot[:, None, 3:]
        uv = cabin.K[:2, 2] + cabin.K[0, 0] * p[:, :, :2] / p[:, :, 2:]
        motion = cabin.rolling_offset(uv)
        ((n, pos, mass),) = contours.edges(data.frames, uv + motion, contacts, glass)
        mass = (0.22 if glass else 0.154) * np.clip(mass / 52.0, 0.0, 1.0) * (mass > 13.0)
        gauges.append((j, c.name, n, pos, mass))
        u = np.linspace(-1, 1, len(points))
        scales = dict(shell=np.ones_like(u), pitch=u, arc=np.cos(np.pi * u), flat=np.sin(np.pi * u))
        if not glass:
            scales.update(lip=np.ones_like(u), taper=u)
        xy = cabin.K[:2, 2] + cabin.K[0, 0] * points[:, :2] / points[:, 2:]
        tang = np.gradient(xy, axis=0)[:, ::-1] * [-1.0, 1.0]
        shift = tang / np.linalg.norm(tang, axis=1, keepdims=True) * points[:, 2:] / cabin.K[0, 0]
        controls[j] = Profile(
            c.name,
            points,
            scales,
            n,
            np.sum((pos - motion) * n, axis=2),
            mass,
            3.8,
            c.basis,
            np.column_stack((shift, np.zeros(len(points)))),
        )
    if check:
        # Exclude every fifth frame from this refinement. The original
        # pilot trajectory provides the same prior to both experiments.
        from copy import copy

        held = controls.copy()
        for j, *_ in gauges:
            c = copy(controls[j])
            c.mass = c.mass * (c.frame % 5 != 1)
            held[j] = c
        poses, layout = solve(cabin.K, data.base, held, priors, cabin.base)
        r = Rotation.from_rotvec(poses[:, :3]).as_matrix()
        for j, name, n, pos, mass in gauges:
            c = held[j]
            curve = c.basis @ c.shape(layout)[0]
            p = (r @ curve.T).transpose(0, 2, 1) + poses[:, None, 3:]
            uv = cabin.K[:2, 2] + cabin.K[0, 0] * p[:, :, :2] / p[:, :, 2:]
            dist = np.sum((uv + cabin.rolling_offset(uv) - pos) * n, axis=2)
            sel = (mass > 0.44 * (0.22 if name == "side" else 0.154)) & (
                np.arange(len(dist))[:, None] % 5 == 1
            )
            print(
                f"{name} excluded refinements, {sel.sum()} samples",
                np.percentile(abs(dist[sel]), [50, 90, 99]).round(2),
            )
    return solve(cabin.K, data.base, controls, priors, cabin.base)
