"""Numerical checks for the Wyvern GGX fit and filtered paint joint."""

import numpy as np


def integral(views, rough, radial=384, angles=128):
    """Single scatter, isotropic GGX, height-correlated Smith and Schlick.

    Change the incident direction to the halfway vector h with Jacobian
    4(v.h). Sample in GGX slope space. The radial CDF is sin²(theta)
    after setting tan(angle(n,h)) = alpha tan(theta). Fold the azimuth.
    """
    u = (np.arange(radial) + .5) / radial
    phi = np.pi * (np.arange(angles) + .5) / angles
    rho = np.tan(.5 * np.pi * u[:, None])
    weight = np.repeat(.5 * np.pi * np.sin(np.pi * u), angles)
    v = views[:, None]
    vx = np.sqrt(1 - v*v)
    result = []
    for r in rough:
        a = r*r
        nh = 1 / np.sqrt(1 + (a*rho)**2)
        hx = (a * rho * nh * np.cos(phi)).ravel()
        nh = np.repeat(nh.ravel(), angles)
        vh = v * nh + vx * hx
        nl = np.maximum(2*vh*nh - v, 0)
        smith = nl * np.sqrt(a*a + (1-a*a)*v*v) + v * np.sqrt(a*a + (1-a*a)*nl*nl)
        g = weight * 2 * nl * vh / (nh * smith)
        result.append([g.mean(-1), (g*np.maximum(1-vh, 0)**5).mean(-1)])
    return np.array(result).transpose(1, 0, 2)


def approx(v, r):
    # airframe_radiance.glsl
    a = r*r
    loss = v*a*a * (1.732 - 2.274*v + a*(1.660 + 4.748*v))
    e = 1 - np.maximum(0, loss) / (a*a*(1 + 6.222*v) + .349*v*v)
    t = 1-v
    den = 1 + r*(9.296 + v*(44.105*v - 15.779) + r*(84.611*r - 76.329*v - 15.075))
    assert np.min(den) > 0
    b = (t**5 * (1.4423 + 1.9355*r) + a*((.5848-.7393*t)*t - .04128)) / den
    return e, np.clip(b, 0, e)


def check_ggx():
    e, b = approx(*np.meshgrid(np.linspace(0, 1, 1001), np.linspace(.12, 1, 441)))
    assert np.all((b >= 0) & (b <= e) & (e <= 1))
    v, r = np.linspace(.0025, .9975, 41), np.linspace(.12, 1, 24)
    e, b = integral(v, r)
    v, r = np.meshgrid(v, r)
    fit_e, fit_b = approx(v, r)
    for f0 in (.042, .55):
        reference = f0*e + (1-f0)*b
        before = f0 + (1-r-f0)*(1-v)**5
        after = f0*fit_e + (1-f0)*fit_b
        for label, estimate in [('mirror', before), ('fit', after)]:
            error = estimate-reference
            rms = np.sqrt((error*error).mean())
            print(f'F0 {f0:.3f} {label:6}  RMS {rms:.5f}  peak {np.max(abs(error)):.5f}')
        assert rms < .02


def check_joint():
    # Normalise d, width and depth by the Gaussian shoulder sigma.
    d, w = np.meshgrid(np.linspace(0, 6, 32), np.geomspace(.01, 20, 32))
    depth = .25
    s = 1/(1+w*w/12)
    mean = depth*d*s**1.5*np.exp(-.5*d*d*s)
    u = 1/(1+w*w/6)
    q2 = d*d*u
    second = depth**2*np.sqrt(u)*(.5*(1-u)+u*q2)*np.exp(-q2)
    assert np.min(second-mean**2) >= -1e-14
    z = np.linspace(-9, 9, 1025)
    weights = np.exp(-.5*z*z)
    x = d[..., None] + w[..., None]*z/np.sqrt(12)
    slope = depth*x*np.exp(-.5*x*x)
    for order, analytic in ((1, mean), (2, second)):
        reference = np.average(slope**order, axis=-1, weights=weights)
        error = np.max(abs(analytic-reference))
        print(f'Joint moment {order}   peak {error:.2g}')
        assert error < 1e-12


if __name__ == '__main__':
    check_ggx()
    check_joint()
