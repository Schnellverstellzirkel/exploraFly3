"""Small checks for cuts, perspective projection, derivatives and pose recovery."""
from dataclasses import replace
from time import perf_counter
import argparse
from survey import Mesh, Silhouette, axes, project, fit, np
from plates import wn334, wn334_bottom, vz796


def check_scan(mesh):
    # A rectangle crossed by a diagonal, including cuts on aligned edges.
    uv = np.array([[-.7, 0.], [1.3, 0.], [1.3, 2.], [-.7, 2.]])
    edges = np.array([[0, 1], [1, 2], [2, 3], [3, 0], [1, 3]], dtype=np.uint32)
    mesh.groups['test'] = edges, np.arange(4)
    for axis, lo, hi, left, right in [('tb', -.7, 1.3, 0., 2.), ('lr', 0., 2., -.7, 1.3)]:
        q = np.r_[lo-1, lo, lo, .123, hi, hi+1]
        l, r = (mesh.at(uv, 'test', d, q) for d in axis)
        assert np.isposinf(l[0]) and np.isposinf(l[-1])
        assert np.isneginf(r[0]) and np.isneginf(r[-1])
        np.testing.assert_allclose(l[1:-1], left)
        np.testing.assert_allclose(r[1:-1], right)
    del mesh.groups['test']


def check_chart(mesh):
    # Two sloping triangle sheets with opposite winding in chart space.
    # Include coincident projections, barycentric edge cuts and a gap.
    pts = np.array([[0., 0., 1.], [1., 0., 3.], [0., 1., 0.],
                    [0., 0., -1.], [1., 0., -2.], [0., 1., -3.]])
    tri = np.array([[0, 1, 2], [3, 5, 4], [0, 1, 3]], dtype=np.uint32)
    queries = np.array([[0., 0.], [.2, .3], [0., 1.], [.5, .5], [1., 1.]])
    for sign, expect in [(-1, [-1., -1.8, -3., -2.5, np.inf]),
                         (1, [1., 1.1, 0., 1.5, -np.inf])]:
        actual = np.empty(len(queries))
        mesh.surface(pts, tri, len(tri), queries, len(queries), sign, actual)
        np.testing.assert_allclose(actual, expect)


def check_derivative(mesh, plate):
    survey = Silhouette(mesh, plate)
    p = np.array(plate.start, float) + survey.units*.083
    basis = axes(plate.view, p[3:6])
    np.testing.assert_allclose(basis@basis.T, np.eye(3), atol=1e-14)
    jacobian = survey.jacobian(p)
    full = Silhouette(mesh, plate, compact=False)
    np.testing.assert_allclose(survey.residual(p), full.residual(p), atol=1e-10)
    np.testing.assert_allclose(jacobian, full.jacobian(p), atol=1e-10)
    # Discontinuities at contour switches are excluded by requiring identical
    # edge identities on both sides. The rest include both vertical and oblique cuts.
    active = survey.ends.copy()
    worst = 0.
    count = 0
    for j in range(len(p)):
        step = np.eye(len(p))[j]*survey.units[j]*1e-6
        positive = survey.residual(p+step)
        same = np.all(survey.ends == active, axis=1)
        negative = survey.residual(p-step)
        same &= np.all(survey.ends == active, axis=1)
        fd = (positive - negative)/(2*step[j])
        relative = abs(jacobian[:, j] - fd)/(1 + abs(fd))
        worst = max(worst, np.max(relative[same]))
        count += np.count_nonzero(same)
    print(f'{plate.label}  {count}/{jacobian.size} smooth derivatives, '
          f'peak |analytic-FD|/(1+|FD|) {worst:.2g}')
    assert count > .65 * jacobian.size and worst < 2e-5


def check_synthetic(mesh, plate, camera):
    truth = np.array(camera)
    uv = project(mesh.xyz, plate.view, truth)
    cuts = [replace(c, pixel=c.predict(mesh, uv)) for c in plate.cuts if c.fit]
    assert all(np.isfinite(c.pixel).all() for c in cuts)
    partial = tuple(truth + np.array([1.3, -1.7, .8, -.8, .75, .4, .001]))
    sample = replace(plate, start=partial, cuts=cuts)
    solved = fit(mesh, sample)
    err = np.linalg.norm(uv-project(mesh.xyz, plate.view, solved), axis=1).max()
    print(f'{plate.label}  maximum synthetic reprojection error {err:.3g} px')
    assert err < .005


def timing(mesh, repeats):
    methods = [('active, subset', False, True), ('active, full', False, False),
               ('finite diff, subset', True, True), ('finite diff, full', True, False)]
    elapsed = np.empty((repeats, len(methods)))
    for i in range(repeats):
        estimates = []
        for j in np.roll(np.arange(len(methods)), i):
            _, numeric, compact = methods[j]
            start = perf_counter()
            m = Silhouette(mesh, wn334, compact=compact)
            estimate = m.solve(numeric=numeric)
            elapsed[i, j] = 1000*(perf_counter()-start)
            estimates.append(m.residual(estimate))
        assert np.max(np.ptp(estimates, axis=0)) < .01
    print(f'WN334-side subset {len(Silhouette(mesh, wn334).points)}/{len(mesh.xyz)} vertices')
    print('WN334-side complete optimization ms, p50 p95 max')
    for j, (method, _, _) in enumerate(methods):
        stats = np.percentile(elapsed[:, j], [50, 95, 100])
        print(f'  {method:18s}', *(f'{x:7.2f}' for x in stats))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mesh')
    parser.add_argument('--library', default='build-fuselagefit/profile.so')
    parser.add_argument('--timing', type=int, default=0, metavar='REPEATS')
    args = parser.parse_args()
    mesh = Mesh(args.mesh, args.library)
    check_scan(mesh)
    check_chart(mesh)
    for plate in [wn334, wn334_bottom, vz796]:
        check_derivative(mesh, plate)
    check_synthetic(mesh, wn334, [542., 255., 78., 4.7, -4.6, 3.2, .045])
    check_synthetic(mesh, wn334_bottom, [288., 307., 44., 15.7, 27.5, -2.5, .032])
    if args.timing:
        timing(mesh, args.timing)


if __name__ == '__main__':
    main()
