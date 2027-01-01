"""Summarize global and terrain-dependent source maps against directional rays."""
from pathlib import Path
import re
import sys
import numpy as np


def parse(path):
    lines = Path(path + '.angular').read_text().splitlines()
    ref = np.array([ln.split()[1:] for ln in lines if ln.lstrip().startswith('weighted')], float)
    iso = np.array([ln.split()[1:] for ln in lines if ln.lstrip().startswith('isotropic')], float)
    assert ref.shape == (3, 3) and np.isfinite(ref).all()
    result = {'isotropic rays': iso}
    sets = re.split(r'^Quality (\d+) ', Path(path + '.field').read_text(), flags=re.MULTILINE)
    for i in range(1, len(sets), 2):
        rows = [ln.split() for ln in sets[i + 1].splitlines() if '  global ' in ln]
        baseline = np.array([v[4:7] for v in rows], float)
        estimate = np.array([v[8:11] for v in rows], float)
        assert estimate.shape == ref.shape and np.isfinite(estimate).all()
        if 'global' in result:
            assert np.array_equal(result['global'], baseline)
        result['global'] = baseline
        result['quality ' + sets[i]] = estimate
    return ref, result


def display(label, reference, models):
    print(label, len(reference), 'paths. NRMSE%, absolute RGB RMS ×1000, signed RGB mean ×1000')
    err = {}
    for kind, a in models.items():
        delta = a-reference
        rms = np.sqrt(np.mean(delta**2, axis=0))
        nrmse = np.linalg.norm(delta)/np.linalg.norm(reference)
        print(f'{kind:15s} {100*nrmse:6.2f}', rms.round(4), np.mean(delta, axis=0).round(4))
        err[kind] = nrmse
    return err


if __name__ == '__main__':
    samples = [parse(p) for p in sys.argv[1:]]
    for p, values in zip(sys.argv[1:], samples):
        display(p, *values)
    intersection = set.intersection(*(set(model) for _, model in samples))
    display('combined', np.concatenate([ref for ref, _ in samples]),
            {key: np.concatenate([m[key] for _, m in samples]) for key in sorted(intersection)})
