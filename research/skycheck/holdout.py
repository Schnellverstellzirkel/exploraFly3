"""Independent atmospheric conditions for validation after model selection."""
from pathlib import Path
import sys
import numpy as np
from spectrum import EXTERNAL, coefficients, inputs, sample, stats
from quadrature import Columns

# Disjoint from the initial sky directions, heights, solar angles and aerosols.
AXES = ([.065,.375,2.7,8.,24.], [-3.,-.3,3.,9.,23.,47.,72.],
        [.1,.8,4.2,12.9,27.,37.,63.,83.], [1.,7.,19.,42.,68.,112.,172.])

def test(exe,root):
    nm,W,bins,ozone = inputs()
    methods = [("raw",np.array([680,550,440])-360,np.diag(EXTERNAL))]
    for p,count in ((1.,3),(.75,3),(.75,4)):
        columns = Columns(p)
        idx,M = columns.optimize(count)
        methods.append((f"{count}λ p={p:.2f}",idx,M))
    for label,tau,alpha,scale,ssa,g in (("polar",.018,.85,1.35,.97,.72),
                                         ("hazy",.085,1.45,2.5,.93,.68)):
        coeff = coefficients(nm,bins,ozone,tau,alpha,scale)
        L = sample(exe,root/(label+".holdout"),coeff,scale,ssa,g,AXES)
        ref = L@W
        print(label,"NRMSE / median / p95, in % by geometric group")
        print("              day beam             day E/π              day sky             twilight sky        twilight beam")
        for title,idx,M in methods:
            pred = L[...,idx]@M
            print(f"{title:12s}", *(stats(pred[s],ref[s]) for s in (
                np.s_[:,3:,0],np.s_[:,3:,1],np.s_[:,3:,3:],np.s_[:,:3,3:],np.s_[:,:3,0])))

if __name__=="__main__":
    test(sys.argv[1],Path(sys.argv[2]))
