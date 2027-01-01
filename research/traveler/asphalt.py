"""Fit the worn asphalt in Schläger et al., https://doi.org/10.25835/aq5cdmx7."""

import argparse
import csv

import numpy as np
from scipy.optimize import least_squares


def reflection(alpha, light, view, h2):
    # Same dielectric and height-correlated visibility as binderGGX.
    a = alpha**2
    d = 1 - (1 - a) * (light + view) ** 2 / h2
    nv = np.sqrt(a + (1 - a) * view**2)
    nl = np.sqrt(a + (1 - a) * light**2)
    fresnel = 0.04 + 0.96 * (1 - 0.5 * np.sqrt(h2)) ** 5
    return 0.5 * a * fresnel / (np.pi * d**2 * (light * nv + view * nl))


def sky_reflectance(view, order, alpha=0.512):
    """Integrate the rough dielectric over a unit-radiance upper hemisphere."""
    x, w = np.polynomial.legendre.leggauss(order)
    light = 0.5 * (x[:, None] + 1)
    view = view[:, None, None]
    tangent = np.sqrt((1 - light**2) * (1 - view**2))
    # Fold the symmetric azimuth integral at pi. This puts quadrature
    # nodes near the narrow forward peak even at grazing incidence.
    h2 = 2 * (1 + light * view + tangent * np.cos(0.5 * np.pi * (1 + x)))
    sample = reflection(alpha, light, view, h2)
    return 0.5 * np.pi * np.sum(sample * light * w[:, None] * w, axis=(1, 2))


def sky_fit():
    # Match the powers of squared grazing angle in roadway.glsl. Reserve
    # intermediate directions and increase order for the error check.
    view = np.linspace(0, 1, 81)
    check = 0.5 * (view[1:] + view[:-1])
    for alpha, powers in ((0.512, [0, 4]), (0.185, [0, 2, 4, 6])):
        basis = (1 - view[:, None]) ** powers
        target = sky_reflectance(view, 128, alpha)
        coeff = np.linalg.lstsq(basis, target, rcond=None)[0].round(5)
        estimate = (1 - check[:, None]) ** powers @ coeff
        error = np.max(np.abs(estimate - sky_reflectance(check, 192, alpha)))
        print("Sky reflection", alpha, coeff, "max midpoint error", round(error, 6))


def fit(path):
    with open(path, newline="") as stream:
        rows = [r for r in csv.DictReader(stream) if r["material_name"] == "asphalt"]
    fields = ("theta_in", "phi_in", "theta_out", "phi_out", "brdf")
    values = np.asarray([[float(r[k]) for k in fields] for r in rows])
    ti, pi, to, po = np.deg2rad(values[:, :4]).T
    observed = values[:, 4]
    light, view = np.cos(ti), np.cos(to)
    tangent = np.sin(ti) * np.sin(to) * np.cos(pi - po)
    backscatter = np.maximum(0, tangent) / np.maximum(light, view)
    h2 = 2 * (1 + light * view + tangent)

    def residual(p, select):
        prediction = p[0] + p[1] * backscatter
        if len(p) > 2:
            prediction += p[2] * reflection(p[3], light, view, h2)
        return (prediction - observed)[select]

    # Reserve the entire highest incidence ring, including the off-axis points.
    high = values[:, 0] > 68
    print(f"{len(rows)} samples, {high.sum()} at nominal 72 degrees")
    for training in (~high, np.ones_like(high)):
        for initial in ([0.03, 0.01], [0.03, 0.01, 0.15, 0.45]):
            result = least_squares(residual, initial, args=(training,), bounds=(0, 1))
            error = residual(result.x, high)
            print(
                training.sum(),
                "fit",
                result.x.round(5),
                "72 degree RMS",
                np.sqrt(np.mean(error**2)).round(6),
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("brdf_data_am15g_csv")
    fit(parser.parse_args().brdf_data_am15g_csv)
    sky_fit()
