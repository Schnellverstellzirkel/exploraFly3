"""Measure terrain, taxiway and fence references in the glasses clip, offline."""

import argparse
import subprocess
from pathlib import Path

import markings
import numpy as np
import rollout
import sightlines
import skytrack
from scipy.ndimage import map_coordinates


def unpack(name):
    return subprocess.check_output(["zstd", "-qdc", f"assets/kerrville.{name}.zst"])


class Airfield(rollout.Survey):
    """Use the elevation and pavement samples delivered to the game."""

    def __init__(self):
        raw = unpack("ground")
        if raw[:8] != b"EFKERR02":
            raise ValueError("Unexpected ground format")
        near, far, side = map(int, np.frombuffer(raw, "<u4", 3, 8))
        offsets = (96, 96 + 2 * near**2)

        def field(n, offset, bounds):
            x0, x1, y0, _, lo, hi = np.frombuffer(raw, "<f4", 6, bounds)
            pitch = (x1 - x0) / n
            delta = np.frombuffer(raw, "<u2", n * n, offset).reshape(n, n)
            grid = lo + (hi - lo) / 65535.0 * delta.cumsum(axis=0, dtype=np.uint16)

            def height(x, y):
                uv = [(y - y0) / pitch - 0.5, (x - x0) / pitch - 0.5]
                return map_coordinates(grid, uv, order=1, mode="nearest").astype(float)

            return height

        self.z = field(near, offsets[0], 24)
        self.wide = field(far, offsets[1], 48)
        x0, x1, y0, _ = np.frombuffer(raw, "<f4", 4, 72)
        self.origin = x0, y0
        self.pitch = (x1 - x0) / side
        offset = offsets[1] + 2 * (far**2 + side**2)
        delta = np.frombuffer(raw, "u1", side**2, offset).reshape(side, side)
        self.compact = delta.cumsum(axis=0, dtype="u1")
        self.strokes = markings.main_strip().spans().astype(float)

    def horizon(self, pose, bearing):
        # The region inside the airport uses the high-resolution field.
        # Farther out, trace the 40 m regional grid to the distant ridge.
        d = np.r_[np.arange(80.0, 3150.0, 4.0), np.arange(3150.0, 18300.0, 25.0)]
        x = pose[0] + np.sin(bearing)[:, None] * d
        y = pose[1] + np.cos(bearing)[:, None] * d
        z = self.wide(x, y)
        near = (abs(x) < 2290.0) & (y < 3300.0)
        z[near] = self.z(x[near], y[near])
        index = np.arange(len(bearing)), np.argmax((z - pose[2]) / d, axis=1)
        return np.column_stack((x[index], y[index], z[index]))

    def taxiways(self):
        # Signed distance in the ground material grid locates opposing
        # edges of the parallel taxiway and both threshold connectors.
        x, y = self.origin
        p = self.pitch
        for axis in (0, 1):
            if axis:
                grid, ox, oy = self.compact.T, y, x
                a, b, first, last = -8.0, 254.0, -117.0, -18.0
            else:
                grid, ox, oy = self.compact, x, y
                a, b, first, last = -153.0, -105.0, 8.0, 811.0
            lo, hi = int((a - ox) / p), int((b - ox) / p)
            spans = []
            for index in range(int((first - oy) / p), int((last - oy) / p)):
                row = grid[index, lo:hi].astype(float)
                enter = np.flatnonzero((row[:-1] < 128) & (row[1:] >= 128))
                leave = np.flatnonzero((row[:-1] >= 128) & (row[1:] < 128))
                for start in enter:
                    ends = leave[leave > start]
                    if not len(ends):
                        continue
                    idx = np.array([start, ends[0]])
                    crossing = (127.5 - row[idx]) / (row[idx + 1] - row[idx])
                    l, r = (idx + (0.5 + lo) + crossing) * p + ox
                    if 10.0 < r - l < 19.0:
                        spans.append([(index + 0.5) * p + oy, l, r])
            rows = np.array(spans)
            for group in range(1 + axis):
                pts = rows[(rows[:, 1] > 100) == group] if axis else rows
                station, left, right = pts.T
                xy = np.column_stack(((left + right) * 0.5, station))
                across = (right - left)[:, None] * [0.5, 0.0]
                if axis:
                    xy, across = xy[:, ::-1], across[:, ::-1]
                yield (
                    self.terrain(xy),
                    self.terrain(xy - across),
                    self.terrain(xy + across),
                )

    def fence(self):
        raw = unpack("props")
        if raw[:8] != b"EFSITE02":
            raise ValueError("Unexpected site format")
        n, m = map(int, np.frombuffer(raw, "<u4", 2, 8))
        f = np.frombuffer(raw, "<f4", 5 * m, 16 + n * 36).reshape(-1, 5)
        x, y, u, v, h = f[np.all(abs(f[:, :2]) < 180, axis=1)][0]
        t = np.linspace(0.0, 1.0, 501)
        return self.terrain(
            np.column_stack(((1.0 - t) * u + t * x, (1.0 - t) * v + t * y))
        ) + [0.0, 0.0, h]


def unit(x):
    return x / np.maximum(1.0e-10, np.linalg.norm(x, axis=-1, keepdims=True))


def dot(a, b):
    return np.einsum("...i,...i->...", a, b)


def rolling(uv, previous):
    # Vector form of cabin.rolling_offset for sparse frame IDs.
    t = (uv - [959.5, 539.5]) / 1575.0
    row = -0.01281 * 30 * t[:, 0] / np.sqrt(1 + (2 / 3) * dot(t, t))
    v = row[:, None] * (uv - previous)
    return v / np.sqrt(1.0 + dot(v, v)[:, None] / 25.0)


def project(q, k, points):
    rotation = skytrack.view(q)

    def uv(j):
        return skytrack.image(np.einsum("ni,nij->nj", points - q[j, :3], rotation[j]))

    now = uv(k)
    return now + rolling(now, uv(np.maximum(0, k - 1)))


def peak(scores, t, sigma):
    centre = t[np.argmax(scores, axis=1)]
    weights = scores**2 * np.exp(-0.5 * ((t[None, :] - centre[:, None]) / sigma) ** 2)
    return (weights @ t) / (weights.sum(axis=1) + 0.0001), scores.max(axis=1)


class SurveyFrames:
    """Each sample stores frame, world point, projected pixel, unit
    normal, observed normal displacement, weight and hold-out flag.
    """

    def __init__(self, track, frames, mask):
        self.track, self.frames, self.mask = track, frames, mask
        self.q = track[:, :6]

    def visible(self, grid):
        return np.array(
            [
                skytrack.exterior(self.mask[i], p) & skytrack.clear(self.track[i], p)
                for i, p in enumerate(grid)
            ]
        )

    def sample(self, k, xy):
        u, v = xy.transpose(2, 0, 1)
        x, y = u.astype(int), v.astype(int)

        def row(a):
            return self.frames[k[:, None], a, x] * (1.0 + x - u) + self.frames[
                k[:, None], a, x + 1
            ] * (u - x)

        return row(y) * (1.0 + y - v) + row(y + 1) * (v - y)

    def ridge(self, surface):
        # Recompute the silhouette every ten exposures. Reproject those
        # world points through the individual poses at full frame rate.
        bearing = np.arange(-0.68, 0.78, 0.013)
        ridges = np.stack([surface.horizon(p, bearing) for p in self.q[::10]])
        k = np.repeat(np.arange(len(self.q)), len(bearing))
        pos = ridges[np.arange(len(self.q)) // 10].reshape(-1, 3)
        uv = project(self.q, k, pos)
        x, y = uv.T
        ok = (x >= 170) & (x < 1870) & (y > 252) & (y < 926)
        ok &= self.visible(uv.reshape(len(self.q), -1, 2)).ravel()
        k, uv, pos = k[ok], uv[ok], pos[ok]
        x, y = np.rint(uv).astype(int).T
        t = np.arange(-38, 39)
        a = np.median(
            [
                self.frames[k[:, None], y[:, None] + t, x[:, None] + du]
                for du in (-2, 0, 2)
            ],
            axis=0,
        )
        high = a[:, :10].mean(axis=1)
        low = a[:, 54:62].mean(axis=1)
        # Prefer the strong gradient from bright sky to darker ground.
        w = np.maximum(
            0.0, 0.6 * (a[:, :-4] - a[:, 4:]) + 0.4 * (a[:, 1:-3] - a[:, 3:-1])
        )
        score = w * np.clip((a[:, 2:-2] - high[:, None] + 32.0) / 15.0, 0.0, 1.0)
        index = np.argmax(score, axis=1) + 2
        value = score.max(axis=1)
        w *= np.exp(-0.5 * ((t[2:-2] - t[index, None]) / 3.2) ** 2)
        observed = y + (w @ t[2:-2]) / (w.sum(axis=1) + 0.0001)
        ok = (
            (value > 5.0)
            & (high > 184)
            & (high - low > 9.0)
            & (low > 74)
            & (t[index] < 24)
            & (t[index] > -32)
        )
        weight = np.clip((value - 4.0) / 16.0, 0.2, 1.0) * np.clip(
            (high - low - 7.0) / 18.0, 0.3, 1.0
        )
        # Keep adjacent bearings together when splitting the evidence.
        hold = np.floor(np.arctan2(pos[:, 0], pos[:, 1]) / 0.083).astype(int) % 4 == 2
        return np.column_stack(
            (
                k,
                pos,
                uv,
                np.zeros(len(k)),
                np.ones(len(k)),
                observed - uv[:, 1],
                weight,
                hold,
            )
        )[ok]

    def taxi(self, surface):
        rows = []
        for pos, left, right in surface.taxiways():
            xy, depth = rollout.transform(self.q, pos)
            edge1, _ = rollout.transform(self.q, left)
            edge2, _ = rollout.transform(self.q, right)
            normals = unit(np.gradient(xy, axis=1)[:, :, ::-1] * [-1, 1])
            width = abs(dot(normals, edge2 - edge1))
            x, y = xy.transpose(2, 0, 1)
            ok = (
                (depth > 67.0)
                & (depth < 1120.0)
                & (x > 181)
                & (x < 1590.0)
                & (y > 352.0)
                & (y < 915.0)
                & (width > 2.7)
            )
            ok &= ~((x < 848) & (y > 810) & (np.arange(len(x))[:, None] < 517))
            k, j = np.where(ok & self.visible(xy))
            uv, n, w = xy[k, j], normals[k, j], width[k, j]
            # Bilateral contrast at the observed pavement width.
            t = np.arange(-27.0, 28.0)

            def read(fraction, uv=uv, n=n, w=w, t=t, k=k):
                return self.sample(
                    k,
                    uv[:, None]
                    + n[:, None] * (t[None, :, None] + (w * fraction)[:, None, None]),
                )

            centre = (read(0.0) + read(-0.26) + read(0.26)) / 3.0
            low, high = read(-0.7), read(0.7)
            score = np.maximum(
                0.0, centre - 0.5 * (low + high) - 0.16 * abs(low - high) - 2.0
            )
            score *= (np.minimum(low, high) > 118.0) * np.exp(-0.5 * (t / 16.0) ** 2)
            offset, value = peak(score, t, 3.5)
            weight = np.clip((value - 4.0) / 13.0, 0.0, 1.0) * np.minimum(1.0, w / 7.0)
            hold = j // 14 % 3 == 1
            rows.append(
                np.column_stack((k, pos[j], uv, n, offset, weight, hold))[weight > 0]
            )
        return np.concatenate(rows)

    def fence(self, surface):
        pos = surface.fence()
        # Stop once the line passes below the nose. Keep an additional
        # title margin during the first caption and at the lower right.
        end = np.count_nonzero(self.q[:, 1] < pos[:, 1].min() - 45.0)
        xy, _ = rollout.transform(self.q[:end], pos)
        x, y = xy.transpose(2, 0, 1)
        ok = (x > 285) & (x < 1845) & (y > 465) & (y < 955)
        ok &= (y < 832) | (x > 848) | (np.arange(len(x))[:, None] >= 154)
        ok &= (y < 914) | (x < 1384)
        # Stay clear of the separate shelter and localizer checks.
        ok &= (abs(pos[:, 0]) > 24) & (pos[:, 0] < 42) & (pos[:, 0] > -89)
        k, j = np.where(ok & self.visible(xy))
        tan = unit(np.gradient(xy, axis=1)[k, j])
        normal = tan[:, ::-1] * [-1, 1]
        uv = xy[k, j]
        t = np.arange(-22.0, 23.0)
        # Integrate across posts. Use the falling contrast of the top
        # boundary so cast shadows do not displace the lower edge.
        line = uv[:, None] + normal[:, None] * t[None, :, None]
        a = np.mean(
            [self.sample(k, line + tan[:, None] * i) for i in range(-3, 4)], axis=0
        )
        gradient = 0.6 * (a[:, 2:-6] - a[:, 6:-2]) + 0.4 * (a[:, :-8] - a[:, 8:])
        score = np.maximum(0.0, gradient - 2.0) * (a[:, 4:-4] > 88.0)
        score *= np.exp(-0.5 * (t[4:-4] / 10.0) ** 2)
        offset, value = peak(score, t[4:-4], 2.2)
        weight = np.clip((value - 4.0) / 13.0, 0.0, 1.0)
        hold = np.floor(pos[j, 0] / 12.0).astype(int) % 3 == 1
        return np.column_stack((k, pos[j], uv, normal, offset, weight, hold))[
            weight > 0
        ]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("luma", type=Path)
    parser.add_argument("mask", type=Path)
    parser.add_argument("seed", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    survey = Airfield()
    sequence = SurveyFrames(
        skytrack.read(args.seed),
        sightlines.Frames(args.luma),
        skytrack.exclusion(args.mask),
    )
    observations = {}
    for name in ("ridge", "taxi", "fence"):
        rows = getattr(sequence, name)(survey)
        observations[name] = rows
        print(name, len(rows), "samples", int(rows[:, -1].sum()), "reserved")
    np.savez(args.output / "sites.npz", **observations)
