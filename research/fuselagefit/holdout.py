"""Fit cameras without the surfaces being questioned. Compare fixed, global shapes."""
from dataclasses import replace
import argparse
from survey import Mesh, fit, np, project, rms
from plates import plates, validation

# Conservative alternative in metres. Only the upper loft curvature and fin cap
# change, shared by every pose. This is diagnostic code and never feeds the game.
PROPOSED_CROWN = 3.275
PROPOSED_RIDGE = np.array([.64, .70, .714, .822, .984, 1.191])
EARLY_CROWN = 3.151
EARLY_RIDGE = np.array([.64, .72, .77, .922, 1.08, 1.191])
STATIONS = np.array([-6.1, -5.20, -4.45, -3.55, -2.65, -1.58])


def supports(mesh, p, plate, stretch):
    uv = project(mesh.xyz, plate.view, p)
    uv[:, 1] = p[1] + stretch*(uv[:, 1]-p[1])
    return np.concatenate([c.predict(mesh, uv)-c.pixel for c in plate.cuts])


def pair(mesh, candidate, plate, stretch=1., distance=None):
    # The second set of upper-body cuts is aft of the hood. Akin to a
    # leave-one-region-out test, both the crown and aft deck are hidden.
    aft, = [c for c in plate.cuts if c.name == 'body.t'][1:]
    crown, = [c for c in plate.cuts if c.name == 'fin.t']
    fixed = [c for c in plate.cuts if c is not aft and c is not crown]
    camera = fit(mesh, replace(plate, cuts=fixed), fixed_distance=distance, stretch=stretch)
    targets = replace(plate, cuts=[crown, aft])
    base = supports(mesh, camera, targets, stretch)
    alt = supports(candidate, camera, targets, stretch)
    calib = supports(mesh, camera, replace(plate, cuts=[c for c in fixed if c.fit]), stretch)
    return camera, base, alt, calib


def trial(mesh, crown=PROPOSED_CROWN, ridge=PROPOSED_RIDGE):
    from copy import copy
    from scipy.interpolate import PchipInterpolator
    new = copy(mesh)
    new.xyz = mesh.xyz.copy()
    # Vertically scale only the upper fin. The lower junction and planform
    # remain unchanged. Preserve camber and transverse section radii.
    ids = mesh.mat == 4
    z = new.xyz[ids, 2]
    base = 1.45
    new.xyz[ids, 2] += np.clip((z-base)/(z.max()-base), 0., 1.)*(crown-z.max())
    # Use a smooth station displacement of the upper skin. Preserve keel.
    side = mesh.xyz[:, [1, 2]].copy(order='C')
    upper = mesh.at(side, 'body', 'b', STATIONS)
    lower = mesh.at(side, 'body', 't', STATIONS)
    ids = (mesh.mat == 0) & (mesh.xyz[:, 1] > STATIONS[0]) & (mesh.xyz[:, 1] < STATIONS[-1])
    y = new.xyz[ids, 1]
    lo = PchipInterpolator(STATIONS, lower)(y)
    hi = PchipInterpolator(STATIONS, upper)(y)
    offset = PchipInterpolator(STATIONS, ridge-upper)(y)
    new.xyz[ids, 2] += np.clip((new.xyz[ids, 2]-lo)/(hi-lo), 0., 1.)*offset
    return new


def run(mesh, candidate, cases, subjects):
    for stretch, distance in cases:
        print(f'Vertical scale {stretch:.3f}, distance {distance or "fitted"}')
        print('  photo       1/D     s    calib   fin px old new     aft px means old new     combined RMS old new')
        before, after = [], []
        for plate in subjects:
            if plate.view not in ['port', 'star']:
                continue
            p, base, alt, calib = pair(mesh, candidate, plate, stretch, distance)
            print(f'  {plate.label:11s} {p[6]:.3f} {p[2]:5.1f} {rms(calib):6.2f}'
                  f'      {base[0]:6.2f} {alt[0]:6.2f}'
                  f'          {base[1:].mean():6.2f} {alt[1:].mean():6.2f}'
                  f'           {rms(base):6.2f} {rms(alt):6.2f}')
            before.extend(base)
            after.extend(alt)
        print(f'  Combined {len(before)} cuts RMS px  '
              f'{rms(np.array(before)):.3f} -> {rms(np.array(after)):.3f}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mesh')
    parser.add_argument('--library', default='build-fuselagefit/profile.so')
    parser.add_argument('--sensitivity', action='store_true')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--candidate', help='Compare a second exported mesh')
    group.add_argument('--reconstruct', action='store_true',
                       help='Approximate the early stations on a later mesh for a repeat test')
    args = parser.parse_args()
    mesh = Mesh(args.mesh, args.library)
    if args.reconstruct:
        candidate = mesh
        mesh = trial(candidate, EARLY_CROWN, EARLY_RIDGE)
    elif args.candidate:
        candidate = Mesh(args.candidate, args.library)
    else:
        candidate = trial(mesh)
    cases = [(1., None)]
    if args.sensitivity:
        cases += [(.98, None), (1.02, None), (1., 40), (1., np.inf)]
    print('Initial comparisons')
    run(mesh, candidate, cases, plates)
    print('Additional comparison subjects')
    run(mesh, candidate, cases, validation)


if __name__ == '__main__':
    main()
