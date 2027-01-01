"""Check the spectral moments of the grass shoot profiles in pasture.glsl."""

import numpy as np


def moments(order):
    # Average the square of a single-root response over its support disk
    # then multiply by the root density. Cross-terms between independent
    # zero-mean roots vanish. Quadrature is uniform in squared radius.
    radius2 = .75
    p, w = np.polynomial.legendre.leggauss(order)
    r = np.sqrt(radius2 * (1 + p[:, None]) / 2)
    theta = np.arange(order) * (2 * np.pi / order)
    x, y = r * np.cos(theta), r * np.sin(theta)
    weights = w[:, None] * (np.pi * radius2 / (np.sqrt(3) * order))
    a = 1 - r**2 / radius2
    phi = a**2
    dx = -4 * a * x / radius2
    dy = -4 * a * y / radius2
    dxx = 8 * x**2 / radius2**2 - 4 * a / radius2
    dxy = 8 * x * y / radius2**2

    def energy(field, extra_x=0., extra_y=0.):
        # The 16-bit intercept and two 8-bit slopes include both endpoints.
        uniform = (65537 / 65535) / 12
        tilt = (257 / 255) * .56**2 / 3
        tangents = (x * field + extra_x)**2 + (y * field + extra_y)**2
        return np.sum(weights * (uniform * field**2 + tilt * tangents))

    # Each response is the radial profile times a tilted plane.
    return np.array([energy(phi), energy(dx, phi), energy(dxx, 2 * dx), energy(dxy, dy, dx)])


def main():
    coarse = moments(16)
    fine = moments(32)
    np.testing.assert_allclose(coarse, fine, rtol=1e-10)
    power, slope, xx, xy = fine
    # First-order attenuation of RMS amplitude by a Gaussian footprint,
    # averaged over its orientation. Both factors multiply the trace.
    filters = np.array([.5 * slope / power, .25 * (xx + xy) / slope])
    # Each parallax shift adds the accumulated variance of the previous
    # tier's slope times squared viewing slope to the relative footprint.
    growth = np.cumsum(slope * np.square([.047 / .31, .022 / .092]))
    np.testing.assert_allclose(filters, [2.65, 6.62], atol=.005)
    np.testing.assert_allclose(growth, [.0064, .0223], atol=.00005)
    print("Density and slope RMS", np.sqrt(fine[:2]))
    print("Filter exponents", filters)
    print("Accumulated slope variances", growth)


if __name__ == "__main__":
    main()
