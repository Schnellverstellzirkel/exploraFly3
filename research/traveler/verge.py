"""Directional-hemispherical reflectance of a uniform cut patch under the KERV sun."""

import numpy as np


def phases(c):
    q = c * c
    p = .212206591 * (1 + q * (.51672705 + q * (-.02830003 + q * .08236931)))
    return p + c / 3, p - c / 3


def reflectance(live, value, count, contrast=0., tuft=0.):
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
    # Both paths through the same uniform, level patch. Perturb only the
    # upper interception and wax parameters to test their limiting values.
    u, t = 2 / np.pi * eye * side, 2 / np.pi * light * sun
    top = np.exp(-area * upright * (1 + tuft) * (u + t))
    mat = np.exp(-.5 * area * (1 - upright) * (eye + light))
    a = 3 * np.pi / 8 * sun * (1 - top) * u / (u + t)
    b = top * (1 - mat) * eye / (eye + light)
    blades = phases(h)
    cosine = h * side * sun + v * l
    litter = phases(cosine)
    # To see the illuminated bright gaps the path through the lower
    # straw mat must remain open to both the sun and the eye.
    gaps = np.exp(-.067 * (eye * eye + light * light - 2))
    facing = .16 * (1 - tuft) * gaps**2
    tissue = .96**2 * (1 - (1 - v)**5) * (1 - (1 - l)**5)
    b *= 1 - facing * (1 - tissue)

    # pi times the dielectric BRDF. This return carries the beam spectrum.
    h2 = 2 * (1 + cosine)
    alpha2 = (.099 + .034 * tuft)**2
    d = 1 - (1 - alpha2) * (v + l)**2 / h2
    gv = np.sqrt(alpha2 + (1 - alpha2) * v**2)
    gl = np.sqrt(alpha2 + (1 - alpha2) * l**2)
    fresnel = .04 + .96 * (1 - .5 * np.sqrt(h2))**5
    wax = facing * top * (1 - mat) * .5 * alpha2 * fresnel / (d**2 * (v * gl + l * gv))

    # Cosine-weighted integral divided by pi, including both half-planes.
    weights = v * w[:, None] * w * .5

    def mean(s):
        return np.sum(s * weights)

    direct = np.array([1.45, 2.54, 2.56]) * mean(a * blades[0])
    direct += np.array([1.53, 2.58, 2.40]) * mean(b * litter[0])
    transmitted = np.array([.38, .224, .022]) * mean(a * blades[1])
    transmitted += np.array([.364, .224, .081]) * mean(b * litter[1])
    direct += transmitted * (1 - .22 * live)
    boundary = mean(top * mat)
    hidden = mean(top * mat * (1 - gaps))
    direct *= np.array([1.91, 1.95, 1.44]) / (np.array([1.07, .979, .847]) * 1.04 * l)
    direct += np.array([.89, .81, .67]) * (1 + contrast) * (boundary - hidden)
    direct += np.array([.44, .36, .28]) * hidden
    tint = (1 - live) * np.array([1.13, .99, .704]) + live * np.array([.890, 1.01, .580])
    pigments = np.array([.946, .998, .960]) + live * np.array([.088, .012, .062])
    body = (.13 + .39 * value) * tint * pigments * direct / (1 - np.array([.094, .108, .038]))
    return body + mean(wax)


if __name__ == "__main__":
    for density in [0., -np.sqrt(.5), np.sqrt(.5)]:
        for amount in np.linspace(0, 1, 5):
            coarse = reflectance(amount, 1, 64, .30, density)
            fine = reflectance(amount, 1, 128, .30, density)
            np.testing.assert_allclose(coarse, fine, atol=4e-6)
            assert np.all((fine >= 0) & (fine <= 1))
            print(f"Tuft {density:+.3f} activity {amount:.2f} RGB {fine.round(4)} "
                  f"change {max(abs(fine - coarse)):.2g}")
