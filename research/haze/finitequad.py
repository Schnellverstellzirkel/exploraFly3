"""Test skycheck's two three-band quadratures on sunlit finite Olden rays."""
import sys
import numpy as np
from score import samples
from spectral import EXTERNAL, RADIUS, ROOT, coefficients, column, inputs, trace


def models():
    # Rows are linear RGB weights for each optical sample. The column-grid
    # search in research/skycheck/quadrature.py never uses these camera rays.
    yield np.array([680., 550., 440.]), np.diag(EXTERNAL)
    yield np.array([619., 540., 447.]), np.array([
        [1.246512905, -.024366185, -.031496244],
        [-.239662873, 1.056536856, -.022403265],
        [-.006850032, -.050170671, 1.018899509]])
    yield np.array([614., 538., 446.]), np.array([
        [1.371500000, -.004502116, -.039103026],
        [-.395300193, 1.044944740, .000464762],
        [.023800193, -.058442624, 1.003638264]])


def check(file):
    nm, weights, bins, ozone = inputs()
    data, (_, _, _, _, mirrored) = samples(file)
    assert not mirrored
    keep = np.flatnonzero(data['sun'] > .999)[::53]
    distance, mu, h0 = data['path'][keep].T
    phase = data['phase'][keep]
    print(len(keep), 'sunlit paths, mean range', distance.mean(), 'km')
    nodes, gauss = np.polynomial.legendre.leggauss(16)
    d = distance[:, None]*(1+nodes)*.5
    radius = RADIUS+h0
    height = np.sqrt(radius[:, None]**2+d*(d+2*(radius*mu)[:, None]))-RADIUS
    for label, profile in [('clear', (.005328, 0., 1.2, .9, .8)),
                           ('coastal', (.05, 1.2, 2., .95, .6))]:
        integral = distance[:, None]*np.einsum('ijk,j->ik', column(height, profile[2]), gauss*.5)

        def transport(bands, projection):
            assert np.max(np.abs(projection.sum(axis=0)-EXTERNAL)) < 1e-8
            beta = coefficients(bands, bins, ozone, *profile[:3])
            trans = np.exp(-integral@beta)@projection/EXTERNAL
            direct = [trace(r, u, h, c, profile, beta, 16)[2]@projection
                      for r, u, h, c in zip(distance, mu, h0, phase)]
            return np.asarray(direct), trans

        reference = transport(nm, weights)
        print(label, 'wavelengths nm, direct scatter NRMSE%, neutral transmission NRMSE%')
        for bands, projection in models():
            trial = transport(bands, projection)
            errors = [100*np.linalg.norm(a-b)/np.linalg.norm(b)
                      for a, b in zip(trial, reference)]
            print(bands, *(f'{e:.4f}' for e in errors))


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else ROOT / 'olden.bin')
