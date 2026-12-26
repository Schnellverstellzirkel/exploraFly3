"""Offline roll-command design, using NumPy and SciPy only for the study."""
import warnings

import numpy as np
from scipy.optimize import OptimizeWarning, linprog

hz = 240
dt = 1.0 / hz
rate = 102.0
spring = 48.0
attack = 0.45
floor = 0.15
n = hz


def response(command):
    """Exact Controls spring half steps and rate lag, constant roll authority."""
    roll = value = slope = 0.0
    g = np.exp(-spring * dt * 0.5)
    lag = -np.expm1(-dt / 0.052)
    accel = []
    for u in command:
        for i in range(2):
            dx = value - u
            v = (slope + spring * dx) * dt * 0.5
            value = u + (dx + v) * g
            slope = (slope - spring * v) * g
            if i == 0:
                dw = (value * rate - roll) * lag
                roll += dw
                accel.append(dw * hz)
    return np.array(accel)


def matrices(delays):
    # Full-release and full-reversal deceleration magnitudes. Only the
    # part above the initial press fraction is delayed.
    edge = np.minimum(np.arange(n + 1) / (hz * attack), 1.0)
    area = edge**3 * (1.0 - 0.5 * edge)
    ramp = np.diff(area) * (hz * attack)
    ramp[edge[:-1] >= 1.0] = 1.0
    h = response(np.ones(n))
    k = response(ramp)

    def delayed(a):
        return np.array([np.pad(a, (d, 0))[:n] for d in delays]).T

    stop = floor * h[:, None] + (1 - floor) * delayed(h)
    start = floor * h[:, None] + (1 - floor) * delayed(k)
    return start, stop


def report(delays, weights):
    start, stop = matrices(delays)
    onset = start @ weights
    release = stop @ weights
    reverse = onset + release

    def when(acceleration, target):
        return 1000 * (np.argmax(np.cumsum(acceleration) * dt >= target) + 1) * dt

    # A trough between two local peaks can appear as a second tap.
    dip = np.minimum(np.maximum.accumulate(release), np.maximum.accumulate(release[::-1])[::-1])
    secondary = max(dip - release) / max(release)
    mean = 1000 * (1 - floor) * np.dot(weights, delays) * dt
    taps = " ".join(f"{d}={w:.5f}" for d, w in zip(delays, weights) if w > 1e-6)
    print(f"{mean:5.1f} {max(onset):5.1f} {max(release):5.1f} {max(reverse):5.1f} "
          f"{100 * secondary:4.1f} {when(onset, 3):4.1f} {when(reverse, rate):5.1f} "
          f"{when(reverse, rate + 90):5.1f}  {taps}")


def optimize(delays, mean_ms):
    start, stop = matrices(delays)
    count = len(delays)
    # Minimize peak acceleration on full reversal with unit DC gain,
    # nonnegative weights, bounded mean delay and a single release peak.
    peak = np.argmax(response(np.ones(n)))
    after_peak = np.diff(stop, axis=0)[peak:]
    before_peak = -np.diff(stop, axis=0)[:peak]
    constraints = np.vstack([
        np.column_stack([start + stop, -np.ones(n)]),
        np.column_stack([after_peak, np.zeros(len(after_peak))]),
        np.column_stack([before_peak, np.zeros(len(before_peak))]),
        np.r_[1000 * (1 - floor) * delays * dt, 0.0],
    ])
    with warnings.catch_warnings():
        # SciPy forwards the HiGHS thread cap but warns about the option.
        warnings.filterwarnings("ignore", category=OptimizeWarning, message="Unrecognized options.*threads.*")
        result = linprog(np.r_[np.zeros(count), 1.0], constraints, np.r_[np.zeros(2 * n - 1), mean_ms],
                         [np.r_[np.ones(count), 0.0]], [1.0], bounds=(0, None),
                         method="highs", options={"threads": 1})
    if not result.success:
        raise RuntimeError(result.message)
    report(delays, result.x[:-1])


if __name__ == "__main__":
    print("mean    on   off   rev  dip t3    t0    t90  weights at tick delays")
    report([0], [1.0])
    for mean in (20, 25, 30, 35):
        for taps in (np.arange(25), np.array([0, 14, 18, 24]), np.array([0, 15, 21])):
            optimize(taps, mean)
    report([0, 14, 18, 24], [.58454, .14483, .10794, .16269])
