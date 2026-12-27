"""Sample a robust parametric grade and crossfall from ground returns in a swath."""

import argparse
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from returns import SOUTH, WEST
from scipy import sparse
from scipy.interpolate import BSpline
from scipy.sparse.linalg import spsolve


@dataclass(frozen=True)
class Strip:
    origin: tuple[float, float]
    end: tuple[float, float]
    half: float

    @property
    def length(self):
        return np.linalg.norm(np.subtract(self.end, self.origin))

    @property
    def along(self):
        return np.subtract(self.end, self.origin) / self.length

    def local(self, x, y):
        u, v = self.along
        r, s = x - self.origin[0], y - self.origin[1]
        return r * v - s * u, r * u + s * v

    def observations(self, ground):
        """Measure each metre cell once. Exclude the verge and shoulders."""
        lo = np.floor(np.minimum(self.origin, self.end) - self.half).astype(int)
        hi = np.ceil(np.maximum(self.origin, self.end) + self.half).astype(int)
        y, x = np.mgrid[lo[1] : hi[1], lo[0] : hi[0]]
        lateral, station = self.local(x + 0.5, y + 0.5)
        height = ground[y - SOUTH, x - WEST]
        keep = (
            np.isfinite(height)
            & (abs(lateral) < self.half - 1.0)
            & (station >= 0.0)
            & (station < self.length)
        )
        return lateral[keep], station[keep], height[keep].astype(float)

    def fit(self, x, y, z, layers=2, spacing=15.0):
        """Robust cubic P-splines for the centreline and signed lateral fall."""
        n = max(3, round(self.length / spacing))
        breaks = np.linspace(-3, n + 3, n + 7) * self.length / n
        basis = BSpline.design_matrix(y, breaks, 3)
        data = sparse.hstack(
            [basis.multiply(((x / self.half) ** k)[:, None]) for k in range(layers)], format="csr"
        )
        count = basis.shape[1]
        second = sparse.diags([1.0, -2.0, 1.0], [0, 1, 2], (count - 2, count))
        # Penalize changes in longitudinal grade and give the crossfall a
        # longer correlation length. One coefficient controls a whole section.
        delta = sparse.kron(sparse.diags([5.0, 20.0, 15.0][:layers]), second)
        prior = sparse.kron(sparse.diags([0.0, 0.85, 2.55][:layers]), sparse.eye(count))
        regularizer = delta.T @ delta + prior.T @ prior
        weights = np.ones(len(z))
        for _ in range(5):
            h = data.T.multiply(weights[None, :]).tocsr()
            coef = spsolve(h @ data + regularizer, h @ z)
            weights = 1.0 / np.sqrt(1.0 + ((data @ coef - z) / 0.023) ** 2)
        return BSpline(breaks, coef.reshape(layers, count).T, 3)

    def surface(self, profile, lateral, station):
        co = profile(np.clip(station, 0.0, self.length))
        return np.polynomial.polynomial.polyval(
            lateral / self.half, np.moveaxis(co, -1, 0), tensor=False
        )

    def blend(self, x, y, z, ground):
        profile = self.fit(*self.observations(ground))
        edge = 15.0
        lo, hi = (
            np.minimum(self.origin, self.end) - self.half - edge,
            np.maximum(self.origin, self.end) + self.half + edge,
        )
        region = np.s_[
            np.searchsorted(y[:, 0], lo[1]) : np.searchsorted(y[:, 0], hi[1]),
            np.searchsorted(x[0], lo[0]) : np.searchsorted(x[0], hi[0]),
        ]
        lateral, station = self.local(x[region], y[region])
        # Blend only outside the roll surface. Keep at least one lattice
        # diagonal at full weight so the boundary stencil stays on grade.
        m = np.maximum.reduce((abs(lateral) - self.half, -station, station - self.length))
        t = np.clip((edge - m) / (edge - 4.0), 0.0, 1.0)
        w = (3.0 - 2.0 * t) * t * t
        z[region] += w * (self.surface(profile, lateral, station) - z[region])


# Surveyed endpoints projected into the same local UTM frame as the laser returns.
main = Strip((0.0, 0.0), (0.0, 1829.061294), 15.24)
cross = Strip((-122.081189, 154.988157), (-1208.24538, 11.065124), 8.8392)
strips = (main, cross)


def audit(ground):
    for strip in strips:
        x, y, h = strip.observations(ground)
        hold = (y % 85) < 16
        print(len(h), "stations and offsets,", int(hold.sum()), "held out")
        for count in (1, 2, 3):
            profile = strip.fit(x[~hold], y[~hold], h[~hold], count)
            error = strip.surface(profile, x[hold], y[hold]) - h[hold]
            print(
                count,
                "coefficients per section, abs mm p50/p90/p99",
                np.percentile(abs(error) * 1000, [50, 90, 99]).round(2),
            )
        profile = strip.fit(x, y, h)
        station = np.arange(0.0, strip.length, 0.5)
        print(
            "crossfall (%) p1/p50/p99",
            np.percentile(profile(station)[:, 1] * 100 / strip.half, [1, 50, 99]).round(3),
        )
        print(
            "longitudinal grades (%) p1/p50/p99",
            np.percentile(profile(station, nu=1)[:, 0] * 100, [1, 50, 99]).round(3),
        )


def layout(file):
    with file.open("w") as out:
        print("// Runway axes in survey metres. Generated by research/traveler/grade.py.", file=out)
        for tag, strip in zip(("12", "03"), strips, strict=True):
            ends = ", ".join(f"{e:.6f}" for e in (*strip.origin, *strip.end))
            print(f"const vec4 runway{tag} = vec4({ends});", file=out)
            print(f"const float halfWidth{tag} = {strip.half:.4f};", file=out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("--layout", type=Path)
    args = parser.parse_args()
    if args.layout:
        layout(args.layout)
    audit(np.load(args.cache / "ground.npy", mmap_mode="r"))
