"""White-furnace and directional-response checks for the rough diffuse term."""
import numpy as np
from numpy.polynomial.legendre import leggauss

peak = .5-2./(3.*np.pi)
mean = 2./3.-28./(15.*np.pi)


def integral(u):
    # Azimuth-integrated Fujii projected tangent correlation. The rewritten
    # ratio below is finite at zero elevation cosine.
    h = np.sqrt(np.maximum(0., 1.-u*u))
    t = u*(1.+h+h*h)/(3.*(1.+h))
    return (2./np.pi)*h*(t+.5*(np.arccos(u)-h*u)-1./3.)


def fit():
    u = np.linspace(0., 1., 1025)
    basis = np.stack([u**i for i in range(1, 5)], axis=1)
    c = np.linalg.lstsq(basis, integral(u)-peak, rcond=None)[0]
    print('power coefficients', c)
    return c


def furnace(approx, count=256):
    x, w = leggauss(count)
    l = .5*(x+1.)[:, None]
    projected = (w[:, None]*l)/count
    phi = np.cos(2.*np.pi*np.arange(count)/count)
    ll = np.sqrt(1.-l*l)*phi
    e = 0.
    lo, hi = np.inf, -np.inf
    for v in np.linspace(0., 1., 129):
        s = ll*np.sqrt(max(0., 1.-v*v))
        direct = s/np.where(s>0., np.maximum(.0001,np.maximum(v,l)), 1.)
        k = direct + (peak-approx(l))*(peak-approx(v))/(peak-mean)
        brdf = (1.+k)/(1.+peak)
        lo = min(lo, brdf.min())
        hi = max(hi, brdf.max())
        e = max(e, abs((projected*brdf).sum()-1.))
    return e, lo, hi


if __name__ == '__main__':
    c = np.array([-.32243595, -.11039358, .10234859, .04173122])
    assert np.max(np.abs(fit()-c)) < 1.e-7
    approx = lambda u: peak+u*(c[0]+u*(c[1]+u*(c[2]+u*c[3])))
    mu = np.linspace(0., 1., 10001)
    print('mean', mean, 'numerical', (2.*mu*integral(mu)).sum()/10000)
    print('directional max', np.max(np.abs(approx(mu)-integral(mu))))
    error, lo, hi = furnace(approx)
    print("white furnace max and sampled range", error, lo, hi)
    assert error < .001
    assert lo >= 0.
