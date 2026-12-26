"""Measure D65 linear RGB from Fig. 3 in Juola et al. (2020) for comparison.

Input is the 1181x706 native raster embedded in the paper. No image output.
Run from the root as described in README.md. Shared colorimetry and
Estonian forest data are read from research/botanics/spectra.py.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

sys.path.append("research/botanics")
from spectra import wl, weights, observations

fig = np.asarray(Image.open(Path(".cache/branches/f-000.png")).convert("RGB"), dtype=float)
assert fig.shape == (706, 1181, 3)
# Distinguish the three curves using channel dominance. Ignore the legend
# region (> .64 BRF), axes and paler standard deviation bands.
ys, xs = np.mgrid[:706, :1181]
valid = (xs >= 134) & (xs <= 917) & (ys > 231) & (ys < 566)
lam = (xs - 303.) / 2.049 + 500.
rho = (591. - ys) / 567.
rgb = []
for k in [2, 0, 1]:
    others = np.delete(fig, k, axis=2)
    selected = valid & (fig[..., k] - others.max(axis=2) > 48.)
    col = selected.any(axis=0)
    curve = (selected * rho).sum(axis=0)[col] / selected.sum(axis=0)[col]
    rgb.append(weights @ np.interp(wl, lam[0, col], curve))
    assert col.sum() > 425 and np.min(curve) > 0.
    print("sampled", col.sum(), "columns, range", round(lam[0, col][0]), round(lam[0, col][-1]))
np.set_printoptions(precision=4)
print("D65 spruce, Scots pine, birch")
print("Juola, Finland, nadir\n", np.array(rgb))
print("Kuusk, Estonia, stem\n", observations()["bark"][:, 0] @ weights.T)
print("Kuusk, Estonia, branches\n", observations()["bark"][:, 1] @ weights.T)
