"""Fit sin(pi*x/2) for folded cycles with exact endpoint value and derivative."""
import numpy as np


x = np.linspace(-1., 1., 32769)
d = x*x - 1
y = np.sin(np.pi*x/2) - x*(1 - .5*d)
for terms in [2, 3, 4, 5]:
    basis = np.array([x * d**(2+i) for i in range(terms)]).T
    weights = np.linalg.lstsq(basis, y, rcond=None)[0]
    residual = np.max(np.abs(y - basis @ weights))
    print(terms, ", ".join(format(v, ".16g") for v in weights), residual)
