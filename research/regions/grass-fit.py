"""Numerical audit of the reciprocal grass volumetric term (Lambert units)."""
import numpy as np
from numpy.polynomial.legendre import leggauss


def ross(c):
    return np.sqrt(np.maximum(0., 1.-c*c)) + c*np.arcsin(np.clip(c, -1., 1.))


def angular(mu, phase, count=128):
    # Cosine-weighted irradiance averaged over incoming directions.
    roots, weights = leggauss(count)
    az = np.cos(np.arange(count)*2*np.pi/count)
    light = (roots+1.)[:, None]*.5
    k = np.sqrt(1.-light**2)*az

    def integrate(view):
        c = view*light + np.sqrt(1.-view**2)*k
        return float(np.sum(phase(c).mean(axis=1)*weights*light[:, 0] /
                            (view+light[:, 0])) - np.pi/4)
    return np.array([integrate(v) for v in mu])


if __name__ == "__main__":
    c = np.linspace(0, 1, 10001)
    coeff = np.polynomial.polynomial.polyfit(c*c, ross(c), 3)
    print("phase", coeff)
    err = np.abs(np.polynomial.polynomial.polyval(c*c, coeff)-ross(c))
    print("max phase error", err.max())
    mu = np.linspace(0, 1, 1001)**2
    sky = angular(mu, ross)
    white = np.sum((mu[1:]*sky[1:]+mu[:-1]*sky[:-1])*np.diff(mu))
    print("white sky", white)
    # Positive-denominator least-squares fit over mu with extra samples
    # at grazing angles. Check the rounded coefficients used by the GPU.
    fit = ((1.5664215+mu*(46.095286-mu*50.77705)) /
           (1.+mu*(37.796742+mu*96.70854)))
    w = .0580/.1306
    print("max sky kernel error", np.max(np.abs(fit-sky)))
    print("max relative sky error, canopy", np.max(np.abs(w*(fit-sky)/(1.+w*sky))))
    assert err.max() < .0024
    assert np.abs(fit-sky).max() < .0045
    assert abs(white-.1891844) < 1.e-5
