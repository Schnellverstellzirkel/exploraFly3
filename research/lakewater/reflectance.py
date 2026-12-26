"""Estimate linear sRGB coefficients of broad, positive reflectance spectra.

Approximate glacial and clear-water spectra with two-sided Gaussians.
The profiles are illustrative, not spectroradiometer readings. Normalize by
the RGB response to a perfect diffuser under a 6500 K blackbody. This is
an offline check of order of magnitude and chromaticity for water.glsl.
See README.md for references and limitations.
"""
import numpy as np


nm = np.arange(360., 831.)


def profile(peak, blue, red):
    width = np.where(nm < peak, blue, red)
    return np.exp(-.5 * ((nm - peak) / width)**2)


def color_response(kelvin):
    # Wyman, Sloan and Shirley, JCGT 2013, piecewise CIE 1931 fits.
    xyz = np.array([
        .362 * profile(442., 1/.0624, 1/.0374) +
        1.056 * profile(599.8, 1/.0264, 1/.0323) -
        .065 * profile(501.1, 1/.049, 1/.0382),
        .821 * profile(568.8, 1/.0213, 1/.0247) +
        .286 * profile(530.9, 1/.0613, 1/.0322),
        1.217 * profile(437., 1/.0845, 1/.0278) +
        .681 * profile(459., 1/.0385, 1/.0725),
    ])
    xyz_to_rgb = np.array([
        [3.2404542, -1.5371385, -.4985314],
        [-.9692660, 1.8760108, .0415560],
        [.0556434, -.2040259, 1.0572252],
    ])
    blackbody = nm**-5 / np.expm1(1.438777e7 / (nm * kelvin))
    rgb = xyz_to_rgb @ xyz * blackbody
    return rgb / rgb.sum(axis=1, keepdims=True)


if __name__ == '__main__':
    response = color_response(6500)
    assert np.allclose(response @ np.ones_like(nm), 1)
    for name, peak, blue, red, strength in [
        ('Rock flour', 510., 75., 49., .115),
    ]:
        spectral = profile(peak, blue, red)
        assert np.all((0 <= spectral) & (spectral <= 1))
        chroma = response @ spectral
        print(name, chroma.round(4), 'at', strength, (strength * chroma).round(5))
