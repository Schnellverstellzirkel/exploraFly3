"""Sky, beam, ground return and diffuse irradiance against CIE projection.

Only the independent spectral tables in research/haze are required. No image
inputs or outputs. No fitting to locations, directions or photographs.
"""
from pathlib import Path
import subprocess
import sys
import numpy as np

sys.path.insert(0, "research/haze")
from spectral import EXTERNAL, coefficients, inputs

HS = [0., .7965, .9857964, 5., 12.]
SUN = [-2., .5, 2., 7., 30., 51., 88.]
ELEV = [0., .4, 2., 10.28, 28.08, 45., 75., 89.9]
AZ = [0., 10.21, 30., 75., 90., 135., 180.]
OLDEN = 3 + ELEV.index(10.28) * len(AZ) + AZ.index(10.21)
N = 3 + len(AZ) * len(ELEV)

def sample(exe, path, coeff, scale, ssa, g, axes=(HS, SUN, ELEV, AZ)):
    if not path.exists():
        data = [coeff.shape[1], scale, ssa, g]
        for axis in axes:
            data.extend(axis)
        data.extend(coeff.reshape(3, -1, 3).transpose(1, 0, 2).ravel())
        binary = subprocess.check_output([exe], input=" ".join(map(str, data)).encode())
        path.write_bytes(binary)
    radiance = np.fromfile(path).reshape((-1,len(HS),len(SUN),N,3))
    return radiance.transpose(1,2,3,0,4).reshape(len(HS),len(SUN),N,-1)

def stats(pred, truth):
    norm = np.linalg.norm(truth,axis=-1)
    keep = norm > 1.e-5
    delta = pred[keep] - truth[keep]
    err = np.linalg.norm(delta,axis=-1)
    rms = 100*np.linalg.norm(err)/np.linalg.norm(norm[keep])
    rel = 100*err/norm[keep]
    return f"{rms:7.3f} {np.median(rel):6.2f} {np.percentile(rel,95):6.2f}"

def evaluate(exe, root, profile, tau, alpha, scale, ssa, g):
    nm, weights, bins, ozone = inputs()
    spectral = np.r_[680.,550.,440.,nm]
    coeff = coefficients(spectral,bins,ozone,tau,alpha,scale)
    L = sample(exe,root/(profile+".spectrum"),coeff,scale,ssa,g)
    if L.shape[-1]!=len(nm)+3:
        raise ValueError("Spectral cache has wrong size")
    truth = L[:,:,:,3:] @ weights
    rgb = L[:,:,:,:3]
    print(profile, "reference", len(nm), "wavelengths")
    for idx, name in ((0,"direct"),(1,"E/π"),(2,"J"),(OLDEN,"Olden sky")):
        for i in [0,2]:
            j = SUN.index(51.)
            value = rgb[i,j,idx]*EXTERNAL
            ref = truth[i,j,idx]
            print(f"{HS[i]:.3f} {name} RGB  {np.round(1000*value,3)}"
                  f"  CIE  {np.round(1000*ref,3)}")
    base = np.ones_like(spectral)
    k = spectral/550.
    matrices = {"rgb": np.diag(EXTERNAL)}
    for name, x1, x2 in (("nm",k,k*k), ("ray",k**-4,k**-8),
                         ("ray+ozone",coeff[0],coeff[2]),
                         ("slope+ray",k**-1,k**-4)):
        basis = np.stack((base,x1,x2),axis=1)
        # Reconstruct a smooth spectrum through the three physical samples,
        # then project with the same observer. Exact on the chosen basis.
        matrices[name]=np.linalg.solve(basis[:3].T,basis[3:].T@weights)
    print("relative RGB error %, NRMSE / median / p95")
    print("             beam day              E/π day              sky day              twilight sky")
    for name, M in matrices.items():
        proj = rgb@M
        print(f"{name:10s}", *(stats(proj[s],truth[s]) for s in (
            np.s_[:,3:,0],np.s_[:,3:,1],np.s_[:,3:,3:],np.s_[:,:3,3:])))
        if profile=="clear" and name!="rgb":
            print(np.round(M,6))
    print("All projections normalized to exterior RGB",EXTERNAL)

if __name__=="__main__":
    exe, root = sys.argv[1:3]
    evaluate(exe,Path(root),"clear",.005328,0.,1.2,.9,.8)
    evaluate(exe,Path(root),"coastal",.05,1.2,2.,.95,.6)
