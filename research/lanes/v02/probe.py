#!/usr/bin/env python3
"""Check both probe Jacobians against independent ray-plane intersections."""
import numpy as np


def probe(plane, hemisphere):
    rr = np.square(plane).sum(axis=1, keepdims=True)
    return np.column_stack((2*plane, hemisphere*(1-rr))) / (1+rr)


def dot(a,b):
    return np.sum(a*b, axis=1, keepdims=True)


def main():
    rng = np.random.default_rng(576272)
    count = 65536
    xy = rng.uniform(-1/.82, 1/.82, (count,2))
    h = rng.choice((-1,1), (count,1))
    v = probe(xy,h)
    n = rng.normal(size=(count,3))
    n[:,2] = np.abs(n[:,2])
    n /= np.linalg.norm(n,axis=1,keepdims=True)
    active = (dot(v,n)<-.025).ravel()
    incidence = dot(v,n)[active]
    n, v, h, xy = n[active], v[active], h[active], xy[active]
    k = 1+h*v[:,2:]
    pole = np.column_stack((v[:,:2]/k,h))
    errors = []
    eps = 2.e-7
    for i,axis in enumerate(np.eye(3)[:2]):
        u = axis - v[:,i:i+1] * pole
        differential = k * (u - v * (dot(u,n)/incidence))
        hits = []
        for sign in (-1,1):
            ray = probe(xy + axis[:2]*sign*eps, h)
            hits.append(ray * (incidence/dot(ray,n)))
        reference = (hits[1]-hits[0])/(2*eps)
        errors.append(np.linalg.norm(differential-reference, axis=1)
                      / np.linalg.norm(reference,axis=1))
    e = np.concatenate(errors)
    print(f'{len(e)} derivatives, relative RMS {np.sqrt(np.mean(e**2)):.3g}, '
          f'max {e.max():.3g}, including {np.sum(h*v[:,2:]<0)} overlapping rays')
    if not e.max() < 5.e-7:
        raise ValueError('Probe footprint is inconsistent with the tangent plane')


if __name__ == '__main__':
    main()
