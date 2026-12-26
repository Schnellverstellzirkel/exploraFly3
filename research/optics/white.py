"""Estimate camera chroma changes by tracking panel patches through a head turn."""
import numpy as np
from adapt import track, sample
from invert import invert
from response import linear
from chroma import sensor


def observe(y,cb,cr,pts):
    xy = np.rint(pts*.5-.25).astype(int)
    a = np.clip(xy[:,1,None,None]+np.arange(-2,3)[:,None],0,cb.shape[0]-1)
    b = np.clip(xy[:,0,None,None]+np.arange(-2,3),0,cb.shape[1]-1)
    def chroma(v):
        return (np.median(v[a,b],axis=(1,2))-128)/224
    u,v = chroma(cb),chroma(cr)
    luma = (sample(y,pts)-16)/219
    offset = np.stack([1.5748*v,-.187324*u-.468124*v,1.8556*u],axis=-1)
    return luma[:,None]+offset


def ratios(x):
    return np.log2(x[...,[0,2]]/x[...,[1]])


def changes(x):
    l = ratios(x)
    return l-np.median(l[:5],axis=0)


def summary(t,rgb):
    keep = (rgb.min(axis=(0,2)) >= 15/255) & (rgb.max(axis=(0,2)) <= 240/255)
    raw = rgb[:,keep]
    x, valid = invert(raw)
    assert valid.all()
    good = (x > 0).all(axis=(0,2))
    x,raw = x[:,good],raw[:,good]
    print('usable',len(x[0]),'samples')
    for label,q in [('linear sRGB',linear(raw)), ('camera inverse',x), ('daylight sensor',x@sensor.T)]:
        delta = changes(q)
        change = np.median(delta[-6:],axis=0)
        ref = np.median(ratios(q[:5]),axis=(0,1))
        p = np.percentile(change,[10,25,50,75,90],axis=0)
        print(label,'start',ref.round(3), 'Δ R/G B/G log2 p10 25 50 75 90',p.T.round(3))
    print('time, median gain change, median ratios change in stops')
    g = np.log2(x[...,1])
    dg = g - np.median(g[:5],axis=0)
    for i, time in enumerate(t):
        print(f'{time:8.3f}',f'{np.median(dg[i]):+.3f}',*(f'{v:+.3f}' for v in np.median(delta[i],axis=0)))


if __name__ == '__main__':
    for args in [(72.4,74,(560,425,1200,634)),(72.9,74,(560,350,1180,634)),(73.23,74,(180,120,1050,610))]:
        summary(*track(*args,observe))
