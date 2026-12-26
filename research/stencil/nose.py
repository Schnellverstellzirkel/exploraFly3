"""Fit the camera to the folded 270 photo without using the leading-edge code."""
import argparse
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares, minimize_scalar

from survey import Mesh, axes, project


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mesh')
    parser.add_argument('library')
    parser.add_argument('camera', type=Path)
    args = parser.parse_args()
    mesh = Mesh(args.mesh, args.library)
    y = mesh.xyz[:, 1]
    spinner = mesh.xyz[mesh.mat == 6]
    ring = spinner[np.abs(spinner[:, 1] - 4.991) < .0001]
    lip = mesh.xyz[(mesh.mat == 0) & (y > 4.045)]
    # Coarse landmarks on the 640 x 466 scan. Deck equipment and all
    # geometry outboard of the fold are excluded. Weights are in pixels.
    anchors = np.array([[-.668, 2.458, -.530], [-2.65, 1.34, -.536],
                        [-.79, 2.383, .21], [-.38, .394, 1.04]])
    target = np.array([[353., 274., 4.], [561., 298., 6.],
                       [375., 207., 6.], [520., 165., 8.]])
    extents = [(spinner, [(0, -1, 30., 4.), (1, -1, 127., 6.), (1, 1, 224., 6.)]),
               (ring, [(0, 1, 124., 4.), (1, -1, 133., 6.), (1, 1, 215., 6.)]),
               (lip, [(0, 1, 222., 4.), (1, -1, 131., 5.), (1, 1, 255., 6.)])]

    def residual(p, omit):
        uv = project(anchors, 'front', p)
        error = (uv - target[:, :2]) / target[:, 2:]
        out = list(error[np.arange(len(anchors)) != omit].ravel())
        for points, limits in extents:
            uv = project(points, 'front', p)
            for axis, sign, edge, weight in limits:
                out.append((sign * np.max(sign * uv[:, axis]) - edge) / weight)
        return out

    # Leading surface in the local x,z plane, including airfoil curvature.
    wing = mesh.chart(2, (0, 2, 1), 1)
    observed = np.array([465., 295.5])
    for omit in range(-1, len(anchors)):
        start = [450., 220., 80., 49., -8., 12., .044]
        result = least_squares(residual, start, args=(omit,), x_scale='jac', loss='soft_l1',
                               bounds=([300, 150, 30, 10, -40, -10, 0],
                                       [650, 380, 150, 75, 15, 32, .10]))
        if not result.success:
            raise RuntimeError(result.message)
        p = result.x
        if omit < 0:
            with args.camera.open('w') as stream:
                print(640, 466, *p[:3], p[6], file=stream)
                np.savetxt(stream, axes('front', p[3:6]))

        def at(x, dz=0.):
            z = -.490386 - .053205 * (x - 1.4) + dz
            surface = wing([-x], [z])[0]
            return project(np.array([[-x, surface, z]]), 'front', p)[0]

        def miss(x):
            return np.linalg.norm(at(x) - observed)

        fit = minimize_scalar(miss, bounds=(1., 2.55), method='bounded')
        width = at(1.40 + .103)[0] - at(1.40 - .103)[0]
        height = at(1.40, -.0375)[1] - at(1.40, .0375)[1]
        print(f'omit {omit:2d}   best station {fit.x:.3f} m   '
              f'miss {miss(1.68):.2f} -> {miss(1.40):.2f} px   '
              f'centre {at(1.40).round(2)}   ink {width:.2f} x {height:.2f} px')


if __name__ == '__main__':
    main()
