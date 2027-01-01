"""Directional-hemispherical reflectance of a uniform cut patch under the KERV sun."""

import numpy as np


def phases(c):
    q = c * c
    p = .212206591 * (1 + q * (.51672705 + q * (-.02830003 + q * .08236931)))
    return p + c / 3, p - c / 3


def reflectance(live, value, count, contrast=0.):
    # Both leaf populations are symmetric about the solar plane.
    x, w = np.polynomial.legendre.leggauss(count)
    v = .5 * (1 + x[:, None])
    l = .39 / np.linalg.norm([-.34, .90, .39])
    side, sun = np.sqrt(1 - v * v), np.sqrt(1 - l * l)
    h = np.cos(.5 * np.pi * (1 + x))
    upright = .26 + .36 * live
    wet = np.clip((live - .15) / .40, 0, 1)
    dry = 1 - wet * wet * (3 - 2 * wet)
    area = (.42 + .52 * live) * (1 - .06 * dry)
    eye = 1 / np.sqrt(.01 + .99 * v * v)
    light = 1 / np.sqrt(.01 + .99 * l * l)
    # Zero lean, unoccluded, no clumping, both paths through the same patch.
    u, t = 2 / np.pi * eye * side, 2 / np.pi * light * sun
    top = np.exp(-area * upright * (u + t))
    mat = np.exp(-.5 * area * (1 - upright) * (eye + light))
    a = 3 * np.pi / 8 * sun * (1 - top) * u / (u + t)
    b = top * (1 - mat) * eye / (eye + light)
    blades = phases(h)
    litter = phases(h * side * sun + v * l)
    # To see the illuminated bright gaps the path through the lower
    # straw mat must remain open to both the sun and the eye.
    gaps = np.exp(-.067 * (eye * eye + light * light - 2))
    samples = [a * blades[0], b * litter[0], a * blades[1] + b * litter[1],
               top * mat, top * mat * (1 - gaps)]
    # Cosine-weighted integral divided by pi, including both half-planes.
    leaves, ground, through, boundary, hidden = [np.sum(s * v * w[:, None] * w * .5) for s in samples]
    direct = np.array([1.45, 2.34, 2.12]) * leaves + np.array([1.57, 2.49, 2.21]) * ground
    direct += np.array([.364, .224, .081]) * ((1 - .22 * live) * through)
    direct *= np.array([1.91, 1.95, 1.44]) / (np.array([1.07, .979, .847]) * 1.04 * l)
    direct += np.array([.89, .81, .67]) * (1 + contrast) * (boundary - hidden)
    direct += np.array([.44, .36, .28]) * hidden
    tint = (1 - live) * np.array([1.13, .99, .704]) + live * np.array([.890, 1.01, .580])
    return (.13 + .39 * value) * tint * direct / (1 - np.array([.094, .108, .038]))


if __name__ == "__main__":
    for amount in np.linspace(0, 1, 5):
        coarse = reflectance(amount, 1, 32, .30)
        fine = reflectance(amount, 1, 64, .30)
        np.testing.assert_allclose(coarse, fine, atol=4e-6)
        assert np.all((fine >= 0) & (fine <= 1))
        print(f"Activity {amount:.2f} bound {fine.round(4)} change {max(abs(fine - coarse)):.2g}")
