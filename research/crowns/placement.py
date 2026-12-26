"""Numerical validation of projected 10 m stand synthesis, no image processing."""
from pathlib import Path
import sys
import numpy as np
from scipy.spatial import cKDTree

D = 409
source, features, synthetic, combined = map(Path, sys.argv[1:5])
mode = sys.argv[5] if len(sys.argv) > 5 else 'dev'
data = np.fromfile(features, '<f4').reshape(-1, 7)
index = np.arange(len(data))
x, y = index % D, index // D
fold = ((x // 51) * 3 + y // 51) % 5
margin = (x >= 2) & (x <= 406) & (y >= 2) & (y <= 406)
selected = margin & (fold == {'dev': 0, 'test': 2}[mode])
print(mode, selected.sum(), 'cells')


def read(path, first=0):
    return np.fromfile(path, dtype='<u2,<u2,u1,u1', offset=first)


def decode(records):
    a, b, h, r = (records[k] for k in records.dtype.names)
    return (a+.5)/16, (b+.5)/16, h/6, r/32


def cell(x, y):
    return (x // 10).astype(int) + (y // 10).astype(int) * D


actual, proposal, merged = read(source, 12), read(synthetic), read(combined)
# Olden must be identical across the complete interior of the observed swath.
a, b, _, _ = decode(merged)
inner = (a > 1.5) & (a < 4094.5) & (b > 1.5) & (b < 4094.5)
if not np.array_equal(actual, merged[inner]):
    raise RuntimeError('Measured crowns changed')
print('retained', len(actual), 'measured and', (~inner).sum(), 'seam candidates')


def columns(records):
    x, y, h, r = decode(records)
    keep = (x < D*10) & (y < D*10)
    return x[keep], y[keep], h[keep], r[keep]


def mean(count, ids, w):
    return np.bincount(ids, weights=w, minlength=len(data))/np.maximum(count, 1)


def evaluate(name, rows):
    x, y, h, r = rows
    k = cell(x, y)
    q = selected[k]
    pts = np.column_stack((x, y))
    nn, neighbour = cKDTree(pts).query(pts[q], k=2)
    d, near = nn[:, 1], neighbour[:, 1]
    if name == 'generated' and d.min() < 1:
        raise RuntimeError('Synthetic seam too close')
    count = np.bincount(k, minlength=len(data))
    print('%s · %d trees %d occupied of %d · Hcorr %.3f Rcorr %.3f' %
          (name, q.sum(), (count[selected] > 0).sum(), selected.sum(),
           np.corrcoef(h[q], h[near])[0, 1], np.corrcoef(r[q], r[near])[0, 1]))
    for label, values in [('count', count[selected]), ('height', h[q]), ('radius', r[q]),
                          ('NN', d)]:
        print('%s μ %.3f σ %.3f p0/1/10/50/90/99/100' % (label, values.mean(), values.std()),
              np.round(np.percentile(values, [0, 1, 10, 50, 90, 99, 100]), 2))
    def coeff(u, period):
        return abs(np.exp((2j*np.pi/period)*u[q]).mean())
    print('10m first harmonic x/y %.4f %.4f · second %.4f %.4f · 128m %.4f %.4f' %
          tuple(coeff(v, f) for f in [10, 5, 128] for v in [x, y]))
    print('NN below 1.5/2m', (d < 1.5).mean().round(4), (d < 2).mean().round(4))
    return np.column_stack((count, mean(count, k, h), mean(count, k, r),
                            mean(count, k, np.pi*r*r)*count/100))


def blocks(rows, scale=10):
    # Discard partial groups touching other validation folds.
    n = D // scale
    keep = selected.reshape(D, D)[:n*scale, :n*scale].reshape(n, scale, n, scale).all((1, 3))
    grid = rows.reshape(D, D, 4)[:n*scale, :n*scale].reshape(n, scale, n, scale, 4).copy()
    grid[..., 1:3] *= grid[..., :1]
    metrics = grid.sum((1, 3))[keep]
    metrics[:, 1:3] /= np.maximum(metrics[:, :1], 1)
    metrics[:, 3] /= scale*scale
    return metrics


def errors(ref, estimate):
    for scale in [1, 5, 10]:
        truth, pred = blocks(ref, scale), blocks(estimate, scale)
        volume = truth[:, 0] > 0
        both = volume & (pred[:, 0] > 0)
        print('%dm cells %d active in both %d' % (scale*10, len(truth), both.sum()))
        for i, label in enumerate(['count', 'height', 'radius', 'crown area / ground']):
            include = both if i in (1, 2) else np.ones(len(truth), dtype=bool)
            observed, inferred = truth[include, i], pred[include, i]
            delta = inferred - observed
            print(' %-19s %.3f → %.3f · bias %+.3f MAE %.3f RMS %.3f corr %.3f' %
                  (label, observed.mean(), inferred.mean(), delta.mean(), abs(delta).mean(),
                   np.mean(delta**2)**.5, np.corrcoef(observed, inferred)[0, 1]))
    print('cover bins n / measured / estimated rows per cell')
    for lo in range(0, 16, 2):
        subset = selected & (data[:, 6] >= lo) & (data[:, 6] < lo+2)
        print(lo, subset.sum(), ref[subset, 0].mean().round(2), estimate[subset, 0].mean().round(2))


observed = columns(actual)
reference = evaluate('measured', observed)
estimated = evaluate('generated', columns(proposal))
errors(reference, estimated)
# A density-fitted, independently marked Poisson alternative. Exclude the
# 510 m holdout fold from estimating its gain and empirical size distribution.
rng = np.random.default_rng(13271)
h, dx, dy, _, ndvi, _, q = data.T
support = (h > 0) & (h < 1000) & (np.hypot(dx, dy) <= 1.75) & (ndvi >= 7)
q = np.where(support, q, 0)
training = (fold != 2) & margin
gain = reference[training, 0].sum()/q[training].sum()
points = np.repeat(index, rng.poisson(gain*q))
u, v = (points % D + rng.random(len(points)))*10, (points // D + rng.random(len(points)))*10
observed_xy = cell(observed[0], observed[1])
chosen = rng.choice(np.flatnonzero(training[observed_xy]), len(points))
naive = evaluate('linear Poisson', (u, v, observed[2][chosen], observed[3][chosen]))
errors(reference, naive)
