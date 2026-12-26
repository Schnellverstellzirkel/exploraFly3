"""CIE wavelength quadrature for clear-sky atmospheric transport.

The optimization uses no photographs, angular basis or rendered radiances.
Weights integrate a family of Beer-law columns and scattering orders. The
full sky, diffuse irradiance and direct beam from spectrum.py are held out.
"""
from pathlib import Path
import sys
import numpy as np
from spectrum import (AZ, ELEV, HS, SUN, EXTERNAL, OLDEN, N, coefficients,
                      inputs, stats)

class Columns:
    def __init__(self, exponent=.75):
        self.nm, self.W, bins, ozone = inputs()
        self.coeff = coefficients(self.nm,bins,ozone,1.,1.2,1.)
        r,m,o = self.coeff
        molecular = np.r_[0,np.geomspace(.125,600,18)]
        ozone = np.r_[0,np.geomspace(2,600,10)]
        aerosol = [0,.1,.5,1.5]
        paths = np.array(np.meshgrid(molecular, aerosol, ozone)).reshape(3,-1).T
        trans = np.exp(-(paths @ self.coeff))
        # Terms for the direct beam and paths containing one or more
        # molecular or particle scattering events. The spectral powers are
        # normalized on each path to bound the influence of rare bright rays.
        terms = np.stack((np.ones_like(r),r,m,r*r,r*m))
        terms /= np.linalg.norm(terms@self.W,axis=1)[:,None]
        F = np.vstack([term*trans for term in terms])
        # A geometric compromise between relative squared error (power 2)
        # and a photon noise weight (power 1). The exponent is squared by
        # least squares. The original, purely relative metric uses 1 here.
        F /= np.linalg.norm(F@self.W,axis=1)[:,None]**exponent
        self.G = F.T@F
        self.T = self.G@self.W
        self.base = np.sum(self.T*self.W)

    def evaluate(self,idx):
        """For each wavelength tuple minimize total relative squared error.

        Enforce M.sum(axis=0) == EXTERNAL exactly by eliminating the final
        row. Least squares in the remaining rows is inexpensive since all
        integrals are already in the Gram matrices G and T.
        """
        G = self.G[idx[:,:,None],idx[:,None,:]]
        T = self.T[idx]
        D = G[:,:-1,:-1]-G[:,:-1,-1:]-G[:,-1:,:-1]+G[:,-1:,-1:]
        rhs = T[:,:-1,:]-T[:,-1:,:]-(G[:,:-1,-1:]-G[:,-1:,-1:])*EXTERNAL
        M = np.linalg.solve(D,rhs)
        M = np.concatenate((M,EXTERNAL-M.sum(axis=1,keepdims=True)),axis=1)
        loss = np.sum(M*(G@M-2*T),axis=(1,2))
        return 1+loss/self.base, M

    def optimize(self, count, fixed=(), restarts=8):
        rng = np.random.default_rng(952)
        best = np.inf
        domain = np.arange(390,721)-360
        for trial in range(restarts):
            selected = np.array([x-360 for x in fixed],dtype=int)
            for x in range(count-len(fixed)):
                choices = domain[(np.abs(domain[:,None]-selected)>=12).all(axis=1)]
                pick = choices[len(choices)//2] if trial==0 else rng.choice(choices)
                selected = np.append(selected,pick)
            for _ in range(14):
                prev = selected.copy()
                for j in range(len(fixed),count):
                    remaining = np.delete(selected,j)
                    keep = domain[(np.abs(domain[:,None]-remaining)>=12).all(axis=1)]
                    options = np.tile(selected,(len(keep),1))
                    options[:,j] = keep
                    error, _ = self.evaluate(options)
                    selected = options[error.argmin()].copy()
                if np.array_equal(prev,selected):
                    break
            loss, M = self.evaluate(selected[None,:])
            if loss[0]<best:
                best = loss[0]
                order = np.argsort(-selected) if not fixed else np.arange(count)
                values = selected[order].copy(),M[0,order]
            if count-len(fixed)<=1:
                break
        print("Column RMS %7.4f%%"%(100*np.sqrt(best)))
        return values

def unpack(path):
    radiance=np.fromfile(path).reshape((-1,len(HS),len(SUN),N,3))
    return radiance.transpose(1,2,3,0,4).reshape(len(HS),len(SUN),N,-1)[...,3:]

def compare(root,c,title,idx,M):
    print(title,c.nm[idx].astype(int).tolist())
    print(np.array2string(M,precision=9,suppress_small=True))
    print("λ coefficients per km (Rayleigh, ozone)")
    print(np.array2string(c.coeff[[0,2]][:,idx],precision=10))
    print("relative RGB error %, NRMSE / median / p95")
    print("             beam day              E/π day              sky day              twilight sky           twilight beam")
    for profile in ("clear","coastal"):
        L=unpack(root/(profile+".spectrum"))
        ref=L@c.W
        pred=L[...,idx]@M
        print(f"{profile:10s}", *(stats(pred[s],ref[s]) for s in (
            np.s_[:,3:,0],np.s_[:,3:,1],np.s_[:,3:,3:],np.s_[:,:3,3:],np.s_[:,:3,0])))
        q=(0,SUN.index(51.),OLDEN)
        print("receiver", np.round(1000*pred[q],3), "ref", np.round(1000*ref[q],3),
              "min",np.round(pred.min(),6),"min truth",np.round(ref.min(),6))

def main():
    root=Path(sys.argv[1])
    c=Columns(1. if "--relative" in sys.argv else .75)
    for count,fixed in ((3,(680,550,440)),(4,(680,550,440)),(3,()),(4,()),(5,()),(6,())):
        idx,M = c.optimize(count,fixed)
        compare(root,c,"optimized",idx,M)
    # Equal bins like a 15-sample spectral precomputation, normalized to the
    # exterior white so discretizing the observer has no overall white shift.
    idx = np.rint((np.arange(15)+.5)*470./15).astype(int)
    M = c.W[idx]*EXTERNAL/c.W[idx].sum(axis=0)
    compare(root,c,"15 uniform",idx,M)

if __name__=="__main__":
    main()
