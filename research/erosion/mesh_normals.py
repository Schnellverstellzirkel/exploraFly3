"""Measure angular agreement with the actual regular, uncollapsed triangles."""
from argparse import ArgumentParser
import ctypes as ct
from pathlib import Path

import numpy as np

from analyze import Window, library, TEST, EXTRA
from normals import chart, heights
from filtering import residual, angle


def normal(dx,dy):
    z=1./np.sqrt(1.+dx*dx+dy*dy)
    return dx*z,dy*z,z


def probe(w,path):
    sample = ct.CDLL(str(path.resolve())).vertices
    sample.argtypes = [ct.c_void_p,ct.c_int,ct.c_int,ct.c_int,ct.c_int,ct.c_double,ct.c_int,ct.c_void_p]
    sample.restype = None
    h=heights(w,path)
    detail=normal(h[...,1],h[...,2])
    y,x=np.indices(w.truth.shape,dtype='f')+.5
    macro=chart(w,x,y)
    side=16*((len(x)+18)//10)+1
    v=np.empty((side,side),dtype='f')
    sample(w.grid.ctypes.data,w.left//10,w.bottom//10,side,16,w.shift,0,v.ctypes.data)
    results=[]
    for divisions in (1,2,4,8,16):
        interval=10./divisions
        z=v[::16//divisions,::16//divisions]
        p,q=(x+w.left%10)/interval,(y+w.bottom%10)/interval
        i,j=p.astype(int),q.astype(int)
        a,b,c,d=z[j,i],z[j,i+1],z[j+1,i],z[j+1,i+1]
        lower=(p-i)>=(q-j)
        m=normal(np.where(lower,b-a,d-c)/interval,np.where(lower,d-b,c-a)/interval)
        baseline=angle(m,macro)
        ang=angle(detail,macro)
        err=angle(detail,m)
        diff=(baseline**2-err**2+ang**2)
        r=angle(residual(macro,detail),m)
        sums=[]
        for mask in (w.use,w.use&(macro[2]<.55),w.use&(macro[2]>.72)&(macro[2]<.93)):
            sums.append([mask.sum(), *[np.sum(a[mask],dtype='d') for a in
                         (baseline**2,err**2,r**2,ang**2,.5*diff)]])
        results.append(sums)
    return np.asarray(results)


def report(values):
    for group,name in enumerate(('all','cliff','shelf')):
        print(name, "spacing m · count · triangle normal disagreement RMS° base, analytic, .65 · optimum tangent weight")
        for spacing,(n,base,detail,weighted,signal,xy) in zip((10.,5.,2.5,1.25,.625),values[:,group]):
            if n>100 and signal>0:
                print(f"{spacing:5.3f} {n:.0f}",np.sqrt(np.array([base,detail,weighted])/n).round(2),
                      round(xy/signal,3))


if __name__=="__main__":
    parser=ArgumentParser()
    parser.add_argument("--library",type=Path,default=Path("build-erosion/erosion-sample.so"))
    parser.add_argument("--all",action='store_true')
    args=parser.parse_args()
    function=library(args.library)
    total=0
    for name in TEST+(EXTRA if args.all else ()):
        data=probe(Window(name,function),args.library)
        total+=data
        print(name)
        report(data)
    print("pooled")
    report(total)
