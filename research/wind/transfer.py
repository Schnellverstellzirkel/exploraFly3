"""Generate wind.cpp's finite-difference weights. Requires NumPy, only offline."""
import numpy as np


def signals(radii, bearing, wavelength, height):
    # Wind-axis and cross-axis plane-wave phase over a sample radius.
    k = (2 * np.pi / wavelength).reshape(-1, 1, 1)
    ca = np.cos(bearing).reshape(-1, 1, 1, 1)
    sa = np.sin(bearing).reshape(-1, 1, 1, 1)
    z = height[:, None]
    x, y = k * radii * ca, k * radii * sa
    t = z / radii
    g = 1 / (1 + t * t)
    # First differences, pure second differences, and mixed second differences.
    s = np.sin(x) / (k * radii)
    c = (1 - np.cos(x)) / (k * radii)
    e = np.sin(x) * np.sin(y) / (k * radii)
    w = ca * np.exp(-k * z)

    def inputs(a, b):
        elements = [a * g * g, a * b]
        return np.concatenate(elements, axis=-1)

    def lift(a):
        return inputs(a, t * g * g)

    def speed(a):
        return inputs(a, g)

    for basis, target in [
        ([lift(s), lift(s * np.cos(y))], w),
        ([speed(c), speed(c * np.cos(y))], w * ca),
        ([speed(e)], w * sa),
    ]:
        n = len(basis) * 2 * len(radii)
        yield np.concatenate(basis, axis=-1).reshape(-1, n), target.ravel()


def grid(radii, training):
    if training:
        return signals(radii, np.linspace(0, np.pi / 2, 13), np.geomspace(90, 9600, 40),
                       np.geomspace(12, 1800, 20))
    return signals(radii, np.deg2rad(np.arange(1., 90., 4.)), np.geomspace(94, 9500, 53),
                   np.geomspace(13, 1700, 14))


def coefficients(radii):
    weights = []
    for x, target in grid(radii, True):
        # Mild ridge regularization to avoid amplifying DTM quantization.
        coeff = np.linalg.solve(x.T @ x + .005 * np.eye(x.shape[1]), x.T @ target)
        weights.append(np.round(coeff, 6))

    rms, peak = [], []
    for (x, target), c in zip(grid(radii, False), weights):
        delta = x @ c - target
        rms.append(np.sqrt((delta**2).mean()))
        peak.append(abs(delta).max())
    print("radii", radii, "\nRMS", np.round(rms, 5), "peak", np.round(peak, 5))
    return np.concatenate(weights).reshape(-1, len(radii)).T


if __name__ == "__main__":
    coefficients(np.array([30, 90, 210, 510, 1040, 2000]))
    coefficients(np.array([30, 60, 110, 210, 430, 810, 1610]))
    radii = np.array([30, 60, 110, 210, 430, 810, 1610, 3200])
    for distance, row in zip(radii, coefficients(radii)):
        print("{" + str(distance) + ", " + ", ".join(f"{v:.6f}" for v in row) + "},")
