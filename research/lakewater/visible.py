"""Check the nine reflection samples in shaders/water.glsl.

This is a one-dimensional Beckmann slice through the plane of incidence.
Measure the angular fit before image clipping, parallax or mip filtering.
"""
import numpy as np
from scipy.special import erf
from roughness import fresnel


weights = np.array([.02, .06, .12, .19, .22, .19, .12, .06, .02])


def reference(c, s):
    # Projected area of a facet, Fresnel return and Smith masking along
    # the exiting direction. The view masking factor cancels on normalizing.
    z = np.linspace(-7, 7, 4097)
    slope = s*z
    area = c + np.sqrt(1-c*c)*slope
    f = fresnel(area/np.sqrt(1+slope**2))
    mu = 2*area/(1+slope**2) - c
    a = np.maximum(1e-10, mu)/(s*np.sqrt(np.maximum(1e-10, 2*(1-mu**2))))
    smith = 2/(1 + erf(a) + np.exp(-a*a)/(a*np.sqrt(np.pi)))
    mass = np.where(mu > 0, np.exp(-.5*z*z)*area*f*smith, 0.)
    # Divide the probability interval into the same strata as the shader.
    # Integrate the first moment to recover the centroid of each stratum.
    mass /= mass.sum()
    bounds = np.r_[0., weights.cumsum()]
    moments = np.interp(bounds, mass.cumsum(), (mass*z).cumsum())
    return np.diff(moments)/weights


def fit(c, s):
    h = np.sqrt(1-c*c)
    t = np.clip(1-c/(5.5*h*s), 0., 1.)
    a = s*h*h
    shift = t*(1.342*t-.242+1.011*s) + a*(-2.057+c*(-4.866+8.206*c))
    width = 1-t*(.374+.358*s) + a*(-.324+.927*c)
    skew = t*(.229-.153*t) + a*(.071+.571*c)
    u = np.arange(-4, 5)*.55
    nodes = shift + u*(width+u*skew)
    nodes[0] = max(nodes[0], -c/((1+h)*s))
    return nodes


def check():
    errors = []
    for s in np.linspace(.002, .25, 40):
        tangent = s*np.linspace(0, 6.5, 65)
        for c in np.r_[tangent/np.sqrt(1+tangent**2), np.linspace(.33, .999, 34)]:
            # Reflection rotates twice as far as the facet normal.
            exact = np.arctan(s*reference(c, s))
            estimate = np.arctan(s*fit(c, s))
            errors.append(2*np.degrees(estimate-exact))
    error = np.array(errors)
    rms = np.sqrt(np.mean(error**2 @ weights))
    peak = np.max(np.abs(error))
    print(f'{len(errors)} directions and spreads, angular RMS {rms:.3f}°, peak {peak:.3f}°')
    assert rms < .8 and peak < 6.


if __name__ == '__main__':
    check()
