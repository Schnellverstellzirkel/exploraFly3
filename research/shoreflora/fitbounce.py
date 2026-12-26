"""Re-estimate shader coefficients from the optional output of shoreflora-bounce."""

import sys
import numpy as np
from scipy.optimize import least_squares

# Fit only the even-numbered variants. The separate C++ evaluation checks
# the published rounded coefficients on the other half of the library.
rows = np.fromfile(sys.argv[1], np.float32).reshape(-1, 10)
rows = rows[rows[:, 0] % 2 == 0].astype(np.float64)
shape, area, z, height, radius, mu, sun, cosine, ground, open_sky = rows.T
g = 0.5 * (1.0 - mu)


def estimate(name, seed, target, sample, model, stride=1):
    active = np.flatnonzero(sample)[::stride]
    variables = [a[active] for a in (z, radius, mu, sun, cosine, g)]
    weights = np.sqrt(area[active])
    observed = target[active]

    def error(theta):
        return weights * (model(theta, *variables) - observed)

    result = least_squares(error, seed)
    if not result.success:
        raise ValueError(result.message)
    print(name, np.round(result.x, 5))


def wedge(theta, z, r, mu, sun, cosine, g):
    lobe, rise, spread, tilt = theta
    length = -cosine * ((lobe + tilt * mu) * r + rise * z)
    a = z * (sun + spread) + mu * length
    return 0.5 * (a / np.sqrt(a * a + length * length * (1.0 - mu * mu)) - mu)


def sky(theta, z, r, mu, sun, cosine, g):
    base, tilt, rise, scale = theta
    return g * (base + tilt * mu + rise * z / (z + scale * r))


estimate("beam", [0.5, 0.1, 0.1, 0.1], ground, (cosine < 0.0) & (g > 0.001), wedge, 8)
estimate("diffuse", [0.4, 0.3, 0.3, 0.4], open_sky, g > 0.001, sky)
