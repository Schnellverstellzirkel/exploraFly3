"""Numerical resolution checks for the two-channel terrain normal cache."""
from argparse import ArgumentParser
import ctypes as ct
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

from analyze import Window, library, TEST
from normals import chart


def derivative(w, path, side, div):
    sample = ct.CDLL(str(path.resolve())).grad_vertices
    sample.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.c_int, ct.c_int, ct.c_double,
                       ct.c_void_p]
    sample.restype = None
    data = np.empty((side, side, 2), dtype="f")
    sample(w.grid.ctypes.data, w.left//10, w.bottom//10, side, div, w.shift, data.ctypes.data)
    return data


def encode(dx, dy):
    z = 1. / np.sqrt(1 + dx*dx + dy*dy)
    w = z / np.sqrt(1+z)
    return np.rint(dx*w * 127.), np.rint(dy*w * 127.)


def decode(a, b):
    a, b = a/127., b/127.
    z = 1 - a*a - b*b
    r = np.sqrt(np.maximum(0, 1 + z))
    return a*r, b*r, z


def sample_grid(side, size):
    # Fixed world sample distribution independent of the cache. Avoid
    # commensurate spacing with both the 10 m control and the dyadic pitch.
    a = (np.arange(side,dtype='f')+.5) * (size / side)
    return np.meshgrid(a, a)


def residual(axis, p, k=.65):
    a, b, c = axis
    x, y, z = p
    r = (x*a+y*b+z*c)
    t = np.clip(r+1., 0, 1.)
    a = k*t*t*(3.-2.*t)
    n = [(1-a)*i+a*j for i,j in zip(axis,p)]
    length = np.sqrt(sum(x*x for x in n))
    return [x/length for x in n]


def angle(n, m):
    s = np.sqrt(sum((a-b)**2 for a,b in zip(n,m)))
    return np.degrees(2*np.arcsin(np.minimum(1.,.5*s)))


def report(w, path):
    size = 200
    side = 997
    x, y = sample_grid(side, size)
    axis = chart(w, x-w.left%10, y-w.bottom%10)
    grade = np.divide(1., np.maximum(.001, axis[2]))
    masks = [(grade > 1/.55) & (grade < 1/.2), (grade > 1/.93) & (grade < 1/.72)]
    grads = derivative(w, path, 1281, 64)
    dx,dy = np.moveaxis(grads, -1, 0)
    tx,ty = x*(64./10.), y*(64./10.)
    gx,gy = [nd.map_coordinates(a,(ty,tx),order=1) for a in (dx,dy)]
    z=1./np.sqrt(1.+gx*gx+gy*gy)
    true = residual(axis, (gx*z,gy*z,z))
    print(w.name, "x", w.left, "y", w.bottom, "counts", [m.sum() for m in masks])
    print("pitch · cliff and shelf error RMS/p95/max relative to 0.15625 m, angular RMS")
    qx, qy = encode(dx,dy)
    for skip,taps in ((1,1),(2,1),(4,1),(8,1),(8,4),(16,1),(16,4),(16,16),(32,1)):
        def prefilter(a):
            position = np.arange(0,a.shape[0],skip)
            samples = int(np.sqrt(taps))
            offsets = (np.arange(samples)+.5)*(skip/samples)-.5*skip
            xx=np.clip(position[:,None]+offsets,0,a.shape[0]-1).astype(int)
            return np.rint(a[xx[:,:,None,None],xx[None,None,:,:]].mean(axis=(1,3)))

        def read(a):
            p = np.rint(np.array([ty, tx])*(256./skip)) / 256.
            return nd.map_coordinates(prefilter(a), p, order=1, mode="nearest")
        p = decode(read(qx),read(qy))
        model = residual(axis,p)
        error = angle(model,true)
        signal = angle(model,axis)
        def rms(x):
            return np.sqrt(np.mean(x*x))
        print(f"{skip*10/64:7.4f} x{taps:2}", *[np.asarray([rms(error[m]), np.percentile(error[m],95),
                               np.max(error[m]), rms(signal[m])]).round(2)
                               for m in masks if m.sum() > 0])


if __name__ == "__main__":
    parser = ArgumentParser()
    parser.add_argument("--library", type=Path, default=Path("build-erosion/erosion-sample.so"))
    args = parser.parse_args()
    function = library(args.library)
    for name in TEST:
        w=Window(name,function)
        for dx,dy in ((0,0),(400,400),(0,400)):
            w.left += dx
            w.bottom += dy
            report(w,args.library)
            w.left -= dx
            w.bottom -= dy
