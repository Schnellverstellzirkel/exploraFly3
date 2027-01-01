"""Compile a single non-dimensional fixed-pitch disk curve for the engine."""

import argparse
import re
from pathlib import Path

import numpy as np
from numpy.polynomial.legendre import leggauss

GEOMETRY = Path("shaders/traveler_shaft.inc")
OUTPUT = Path("engine/traveler_disk.inc")
STEPS = 64
ROOT = 0.215
RATED = 150 * 745.6998715822702


def measurements():
    return {
        match[1]: float(match[2])
        for match in re.finditer(r"const float (\w+)\s*=\s*([0-9.]+);", GEOMETRY.read_text())
    }


def sections(count):
    dim = measurements()
    radius = dim["radius"]
    x, w = leggauss(count)
    # Integrate each part of the measured planform separately.
    r, weights = [], []
    for lo, hi in zip(
        [ROOT, dim["pitchRoot"], dim["bladeBreak"], dim["tipStart"]],
        [dim["pitchRoot"], dim["bladeBreak"], dim["tipStart"], radius],
        strict=True,
    ):
        r.append(lo + 0.5 * (x + 1) * (hi - lo))
        weights.append(0.5 * (hi - lo) * w)
    r = np.concatenate(r)
    shape = np.maximum(0, (r - dim["bladeBreak"]) / (radius - dim["bladeBreak"]))
    tip = np.maximum(0, (r - dim["tipStart"]) / (radius - dim["tipStart"]))
    projected = (dim["wideChord"] - dim["taper"] * shape**2) * np.sqrt(1 - tip**2)
    beta = np.arctan(dim["bladeLead"] / (np.maximum(r, dim["pitchRoot"]) + dim["pitchShift"]))
    # The optical chord is seen along the shaft. Restore the width in
    # the pitched section before integrating the aerodynamic forces.
    chord = projected / np.cos(beta)
    # Two blades cancel the 1/2 of the dynamic pressure.
    return r / radius, beta, chord * np.concatenate(weights) / (np.pi * radius**2)


def solve(speed, count=24):
    """Speed is V/(V+omega*R). Return induced speed and torque coefficients."""
    x, beta, area = sections(count)
    v = speed[:, None]
    tangent = (1 - v) * x

    def loads(induced):
        axial = v + induced
        flow = np.hypot(axial, tangent)
        # Mild camber. Blend to a flat plate in deep stall. This is a
        # game polar, without a section survey or compressibility model.
        a = beta + np.deg2rad(2.0) - np.arctan2(axial, tangent)
        s = np.sin(a)
        attached = 1 / (1 + (s / 0.27) ** 8)
        lift = (1.86 + (5.85 - 1.86) * attached) * s * np.cos(a)
        drag = 0.013 + 0.020 * lift**2 + 1.86 * (1 - attached) * s**2
        q = area * flow
        thrust = np.sum(q * (lift * tangent - drag * axial), axis=1, keepdims=True)
        torque = np.sum(q * x * (lift * axial + drag * tangent), axis=1, keepdims=True)
        return thrust, torque

    # Momentum equation on the unbroken streamtube branch.
    def residual(i):
        return loads(i)[0] - 2 * i * (v + i)

    lo = -0.5 * v
    hi = np.full_like(v, 0.5)
    if np.any(residual(lo) < 0) or np.any(residual(hi) > 0):
        raise ValueError("Inflow bracket missing")
    for _ in range(38):
        mid = 0.5 * (lo + hi)
        high = residual(mid) < 0
        lo = np.where(high, lo, mid)
        hi = np.where(high, mid, hi)
    return np.hstack([mid, loads(mid)[1]])


def coefficients(n):
    # Fit values AND tangents jointly. Samples are inside intervals, none
    # coincide with the independent midpoint probes used for validation.
    step = (np.arange(12) + 0.5) / 12
    i = np.repeat(np.arange(n), len(step))
    t = np.tile(step, n)
    columns = (1 - t * t * (3 - 2 * t), t * (1 - t) ** 2, t * t * (3 - 2 * t), -t * t * (1 - t))
    shape = np.zeros((len(t), 2 * (n + 1)))
    for k, b in enumerate(columns):
        shape[np.arange(len(t)), 2 * i + k] = b
    reference = solve((i + t) / n)
    solution = np.linalg.lstsq(shape, reference, rcond=None)[0]
    return solution.reshape(n + 1, 4).astype(np.float32)


def evaluate(u, tab):
    tab = tab.astype(np.float64)
    m = len(tab) - 1
    k = np.minimum((m * u).astype(int), m - 1)
    t = (m * u - k)[:, None]
    v0, v1 = tab[k, :2], tab[k + 1, :2]
    d0, d1 = tab[k, 2:], tab[k + 1, 2:]
    h, left, right = t * t * (3 - 2 * t), t * (1 - t) * (1 - t), t * t * (t - 1)
    return v0 + h * (v1 - v0) + left * d0 + right * d1


def audit():
    x = np.arange(4096) / 4096.0 + 0.5 / 4096
    v = solve(x, 48)
    radius = measurements()["radius"]
    area = np.pi * radius**2
    for steps in (32, 64, 128):
        p = evaluate(x, coefficients(steps))
        # Test all speed ratios up to 2800 rpm and 100 m/s. At fixed
        # ratio thrust errors scale quadratically and power errors cubically.
        u = np.minimum(100 / x, 2800 * (np.pi / 30) * radius / (1 - x))
        wt = 1.225 * area * u * u
        dv = np.abs(p[:, 0] - v[:, 0])
        thrust = 2 * wt * dv * np.abs(x + p[:, 0] + v[:, 0])
        power = wt * u * (1 - x) * np.abs(p[:, 1] - v[:, 1])
        print(steps, "peak errors  m/s, N, W", np.round([max(dv * u), max(thrust), max(power)], 6))
    for rpm, speed in [
        (645, 0),
        (2300, 0),
        (2020, 43.2),
        (1980, 39.4),
        (1820, 27.5),
        (2650, 45),
        (2450, 62),
    ]:
        tip = rpm * (np.pi / 30) * radius
        u = tip + speed
        inflow, q = solve(np.array([speed / u]))[0]
        force = 1.17 * area * u * u
        thrust = force * 2 * inflow * (speed / u + inflow)
        power = force * q * tip
        print(
            rpm,
            speed,
            "N, hp, m/s, efficiency",
            np.round([thrust, 150 * power / RATED, inflow * u, thrust * speed / power], 3),
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    audit()
    if args.write:
        data = coefficients(STEPS)
        OUTPUT.write_text(
            "// Generated by research/traveler/loading.py. Inflow, torque, tangents.\n"
            + "".join("{" + ", ".join(f"{z:.8e}f" for z in row) + "},\n" for row in data)
        )
