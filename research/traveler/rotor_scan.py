"""Observations of a two-bladed rotor on a moving, scanning sensor."""

from dataclasses import dataclass

import cv2 as cv
import numpy as np
from cabin import K
from fit_rig import basis
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

HUB = np.array([0.13286, 0.63571, 2.25])
AXIS = np.array([-0.09731, -0.00316, 0.99525])
MID = K[:2, 2]
FOCAL = K[0, 0]
SIZE = 2 * MID


def unit(x):
    return x / np.linalg.norm(x, axis=-1, keepdims=True)


def shaft(change):
    # Right / down / forward convention of the camera measurements.
    centre = HUB + change[:3]
    axis = unit(unit(AXIS) + [change[3], change[4], 0])
    right = unit(np.array([axis[2], 0.0, -axis[0]]))
    return centre, axis, right, np.cross(right, axis)


def sensor_position(uv, curved):
    """Normalized readout coordinates for a rectified pixel."""
    xy = (uv - MID) / SIZE
    if not curved:
        return xy
    # Second-order match to the equidistant lens, bounded at grazing
    # incidence. Use the same one-rsqrt projection in sensor_scan.glsl.
    t = (uv - MID) / FOCAL
    return xy / np.sqrt(1 + (2 / 3) * np.sum(t * t, axis=1, keepdims=True))


class Camera:
    def __init__(self, track, profiles):
        self.r = Rotation.from_rotvec(track[:, 6:9]).as_matrix()
        self.o = -np.einsum("nik,ni->nk", self.r, track[:, 9:12])
        self.rows = []
        for key in ("seal", "crest"):
            points = profiles[key]
            curve = basis(len(points)) @ points
            x = (self.r @ curve.T).transpose(0, 2, 1) + track[:, None, 9:12]
            self.rows.append(MID + FOCAL * x[:, :, :2] / x[:, :, 2:])

    def visible(self, idx, uv):
        x, y = uv.T
        ok = (x > 95) & (x < 1840) & (y < 1040)
        for t in range(len(self.r)):
            sl = slice(*np.searchsorted(idx, [t, t + 1]))
            bow, nose = (row[t] for row in self.rows)
            ok[sl] &= y[sl] > np.interp(x[sl], *bow.T) + 28
            ok[sl] &= y[sl] < np.interp(x[sl], *nose.T) - 12
        return ok

    def hit(self, idx, uv, change):
        c, axis, right, up = shaft(change)
        v = (uv - MID) / FOCAL
        ray = self.r[idx, 2] + self.r[idx, 0] * v[:, 0:1] + self.r[idx, 1] * v[:, 1:2]
        point = self.o[idx] - c
        point -= ray * ((point @ axis) / (ray @ axis))[:, None]
        return point @ right, point @ up

    def residual(self, track, idx, uv, change, curved=False):
        x, y = self.hit(idx, uv, change)
        rad = np.hypot(x, y)
        scan = sensor_position(uv, curved)
        phase = track[idx, 12] + np.sum(track[idx, 13:15] * scan, axis=1)
        # Fold the two equivalent bearings, preserving which side we see.
        angle = (np.arctan2(x, y) - phase + np.pi / 2) % np.pi - np.pi / 2
        arm = rad - 0.72
        return 1000 * rad * angle - (change[5] + change[6] * arm) * arm, rad

    def roots(self, track, radii, change):
        """Project the linear pilot scan at each radius, for both half-turns."""
        c, _, right, up = shaft(change)
        phase = track[:, 12, None, None] % np.pi + np.array([-np.pi, 0])
        th = phase.copy()
        scan = track[:, None, None, 13:15] / SIZE
        radius = radii[None, :, None, None]

        def transform(v):
            return np.einsum("nik,nabk->nabi", self.r, v)

        # The point's projection determines its exposure time, which in
        # turn determines the point. Differentiate that same projection.
        for _ in range(5):
            radial = np.sin(th)[..., None] * right + np.cos(th)[..., None] * up
            tangent = np.cos(th)[..., None] * right - np.sin(th)[..., None] * up
            x = transform(c - self.o[:, None, None, :] + radius * radial)
            g = transform(radius * tangent)
            uv = x[..., :2] / x[..., 2:]
            duv = (g[..., :2] - uv * g[..., 2:]) / x[..., 2:]
            delta = th - phase - np.sum(uv * FOCAL * scan, axis=-1)
            slope = 1 - np.sum(duv * FOCAL * scan, axis=-1)
            th = th - delta / np.maximum(slope, 0.7)
        return FOCAL * uv + MID, th


def sample(frames, idx, coords):
    result = []
    for t, img in enumerate(frames):
        sl = slice(*np.searchsorted(idx, [t, t + 1]))
        if sl.stop > sl.start:
            pos = (coords[sl] - 0.5).reshape(sl.stop - sl.start, -1, 2).astype("f")
            result.append(cv.remap(img, pos, None, cv.INTER_LINEAR, borderMode=cv.BORDER_REPLICATE))
    return np.concatenate(result).reshape(coords.shape[:-1]).astype("f")


@dataclass
class Strips:
    frame: np.ndarray
    uv: np.ndarray
    radius: np.ndarray
    normal: np.ndarray
    mm_per_pixel: np.ndarray

    def scan(self, frames):
        # Sample across the apparent silhouette, not along scan lines.
        span = np.arange(-144.0, 144.01, 1.5)
        coords = (
            self.uv[:, None, :]
            + span[None, :, None] * self.normal[:, None, :] / self.mm_per_pixel[:, None, None]
        )
        return span, sample(frames, self.frame, coords)

    def peak(self, centres):
        return self.uv + self.normal * (centres / self.mm_per_pixel)[:, None]


def strips(camera, track):
    radii = np.linspace(0.27, 0.928, 36)
    uv, th = camera.roots(track, radii, np.zeros(7))
    t, j, b = np.where((abs(th) < 1.86) & (uv[..., 1] > 2))
    q = uv[t, j, b]
    ok = camera.visible(t, q)
    t, q, j = t[ok], q[ok], j[ok]

    def distance(step):
        return camera.residual(track, t, q + step, np.zeros(7))[0]

    g = 0.5 * np.column_stack(
        (distance([1, 0]) - distance([-1, 0]), distance([0, 1]) - distance([0, -1]))
    )
    return Strips(t, q, radii[j], unit(g), np.linalg.norm(g, axis=1))


def tips(camera, track, change, frames):
    """Measure terminal radial contrast independently of the centreline fit."""
    radii = np.arange(0.765, 1.08, 0.0025)
    uv, th = camera.roots(track, radii, change)
    t, j = np.where(abs(th[:, 63]) < 1.46)
    coord = uv[t, :, j]
    ok = camera.visible(t, coord[:, 63])
    coord, t = coord[ok], t[ok]
    tangent = unit(np.gradient(coord, axis=1)[:, :, ::-1] * [1, -1.0])
    # Three paths on the blade and two along each side for the local light.
    pos = (
        coord[:, :, None, :]
        + np.array([-65, -51, -7, 0, 7, 51, 65])[None, None, :, None] * tangent[:, :, None, :]
    )
    y = sample(frames, t, pos)
    bg = 0.5 * (y[:, :, :2].mean(axis=-1) + y[:, :, -2:].mean(axis=-1))
    fall = gaussian_filter1d(bg - y[:, :, 2:5].mean(axis=-1), 2.4, axis=-1)
    peak = np.median(fall[:, 17:39], axis=-1)
    outer = np.median(fall[:, 102:118], axis=-1)
    amp = peak - outer
    ok = (amp > 25) & (abs(outer) < 15) & (np.std(fall[:, :36], axis=1) < 18)
    q = (fall - outer[:, None]) / np.maximum(amp[:, None], 1)
    slope = (q[:, :-8] - q[:, 8:]) * np.exp(-0.5 * ((radii[4:-4] - 0.929) / 0.025) ** 2)
    cut = slope.argmax(axis=1) + 4
    ok &= (slope.max(axis=1) > 0.25) & (radii[cut] > 0.89) & (radii[cut] < 0.967)
    return t[ok], coord[np.arange(len(t)), cut][ok]


def crossing(q, s, level):
    # Interpolate the outer crossing of a stripe, including partial pixels.
    j = np.where(q > level, np.arange(len(s)), 0).max(axis=1)
    j = np.clip(j, 0, len(s) - 2)
    a = np.arange(len(q))
    t = (q[a, j] - level) / np.maximum(0.001, q[a, j] - q[a, j + 1])
    return s[j] + (s[j + 1] - s[j]) * np.clip(t, 0.0, 1.0)


def measure(paths, frames):
    return measure_profiles(paths.radius, *paths.scan(frames))


def measure_profiles(radius, s, y):
    left, right = [z.mean(axis=1) for z in (y[:, 4:23], y[:, -23:-4])]
    darkness = 0.5 * (left + right)[:, None] + (right - left)[:, None] * s[None, :] / 251 - y
    sm = gaussian_filter1d(darkness, 2.0, axis=1)
    peak = sm[:, abs(s) < 32].max(axis=1)
    signal = sm / np.maximum(peak[:, None], 2.0)
    w = (np.clip((peak - 12) / 32.0, 0, 1.0) * np.exp(-0.5 * ((left - right) / 23.0) ** 2)) ** 1.5
    i, j = s <= 0, s >= 0
    curves = np.stack(
        [
            np.column_stack(
                (
                    crossing(signal[:, i][:, ::-1], s[i][::-1], level),
                    crossing(signal[:, j], s[j], level),
                )
            )
            for level in (0.25, 0.5, 0.75)
        ],
        axis=1,
    )
    centres = curves.mean(axis=-1)
    center = centres[:, 1] * 0.6 + centres[:, 2] * 0.4
    width = curves[:, 1, 1] - curves[:, 1, 0]
    rise = np.mean(abs(curves[:, 2] - curves[:, 0]), axis=-1) * 2.0
    # Reject background structure while allowing for taper, blade pitch,
    # motion blur and displacement from the initial rotor estimate.
    nominal = 120.0 - 60 * np.clip((radius - 0.43) / 0.49, 0, 1.0) ** 1.6
    e = np.maximum(0.0, abs(width - nominal) - 14.0)
    w *= np.exp(-0.5 * (e / 11) ** 2 - 0.5 * ((centres[:, 1] - centres[:, 2]) / 6.0) ** 2)
    w *= np.exp(-0.5 * (np.maximum(0.0, abs(center) - 14.0) / 20.0) ** 2)
    ok = (w > 0.021) & (left > 100) & (right > 100) & (radius < 0.917) & (abs(center) < 50.0)
    return center, width, rise, w * ok
