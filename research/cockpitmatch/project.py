"""Offline screen-space audit of engine gauges against a 1953 Wyvern photo."""
import argparse
import csv
import sys

import numpy as np
from scipy.optimize import least_squares

from layout import HERE, PHOTO, data, keyed, radius, xy


def axes(pose):
    h, p, b = np.deg2rad(pose[3:6])
    x = np.array([np.cos(h), -np.sin(h), 0])
    z = np.array([0, 0, 1])
    f = np.cross(z, x) * np.cos(p) + z * np.sin(p)
    r = x * np.cos(b) - np.cross(x, f) * np.sin(b)
    return np.array([r, -np.cross(r, f), f]).T


def project(pose, principal, centre, normal, radius_m):
    """Project circular rims exactly to axis-aligned bounds under a pinhole."""
    transform = axes(pose)
    point = (centre - pose[:3]) @ transform
    n = normal @ transform
    a, d = point[:, :2], point[:, 2:]
    na, nd = n[:, :2], n[:, 2:]
    # A perspective extremum in either image coordinate t is a solution of
    # (a - t*d)^2 = r^2*(1 + t^2 - (na - t*nd)^2). This treats tilted
    # circles and the displacement between 3D centre and ellipse centre.
    r2 = radius_m[:, None] ** 2
    q = d*d - r2 * (1 - nd*nd)
    assert np.all(q > 0) and np.all(d > 0)
    mid = (a*d + r2*na*nd) / q
    half = np.sqrt(np.maximum(0, mid**2 - (a*a - r2*(1 - na*na)) / q))
    return np.column_stack((mid * pose[6] + principal, half * pose[6]))


def verify_projection(pose, principal, centre, normal, radius_m):
    # Independent dense contour sampling to check the closed form.
    turn = np.linspace(0, 2*np.pi, 4096, endpoint=False)
    r = np.cross([0, 0, 1], normal)
    r = r / np.linalg.norm(r, axis=1, keepdims=True)
    u = np.cross(normal, r)
    circle = (r[:, None] * np.cos(turn)[:, None] + u[:, None] * np.sin(turn)[:, None])
    contour = centre[:, None] + circle * radius_m[:, None, None]
    camera = (contour - pose[:3]) @ axes(pose)
    pixels = principal + pose[6] * camera[:, :, :2] / camera[:, :, 2:]
    low, high = pixels.min(axis=1), pixels.max(axis=1)
    expected = np.column_stack(((low+high)*.5, (high-low)*.5))
    error = np.max(np.abs(project(pose, principal, centre, normal, radius_m)-expected))
    assert error < .001
    return error


def fit(mesh, principal, reference, include, eye):
    """Keep the supplied eye position fixed. Fit only orientation and zoom."""
    def residual(parameters):
        pose = np.concatenate((eye, parameters))
        return (project(pose, principal, *mesh) - reference)[include].ravel()

    limits = ([-20., -65., -15., 350.], [20., -10., 15., 2200.])
    result = least_squares(residual, [0., -36., 0., 850.], bounds=limits, x_scale='jac',
                           loss='soft_l1', f_scale=5.)
    if not result.success:
        raise RuntimeError(result.message)
    assert not np.any(result.active_mask)
    return np.concatenate((eye, result.x))


def read_model(path):
    model = keyed(data(path))
    # The rectangular E2a lives outside the panel photo.
    model.pop('standby', None)
    source = keyed(data(HERE / 'landmarks.csv'))
    rows = [source[k] for k in model]
    reference = np.array([np.r_[xy(r), radius(r)] for r in rows])

    def array(*keys):
        return np.array([[float(r[k]) for k in keys] for r in model.values()])

    normal = array('nx', 'ny', 'nz')
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    # engine/cockpit.cpp gauge(). The widest metal ring is .144R from panel.
    outer = array('glass_m').ravel() / .82
    centre = array('x_m', 'y_m', 'z_m') + normal * ((.144-.176) * outer[:, None])
    assert len(rows) == 23
    print(len(rows), 'gauges,', int((array('blocked_centre') < 0).sum()), 'centres clear,',
          array('visible_core', 'visible_legend').min(axis=0), 'minimum ring visibility',
          file=sys.stderr)
    eyes = array('eye_x', 'eye_y', 'eye_z')
    assert np.all(eyes == eyes[0])
    return (centre, normal, outer), rows, reference, eyes[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', help='CSV output of measure.cpp')
    args = parser.parse_args()
    mesh, rows, reference, eye = read_model(args.model)
    # Exclude two gauges on a separate ledge, one double trim aperture, one
    # unreadable clock and one clipped by the print edge. Still report them.
    include = np.array([r['group'] == 'centre' for r in rows])
    valid = np.array([r['group'] != 'lower' and r['form'] == 'dial'
                      and r['identity'] != 'tentative' and r['id'] != 'fuelOuter'
                      for r in rows])
    assert include.sum() == 6 and valid.sum() == 18
    base = (PHOTO[:2] + PHOTO[2:]) * .5
    pose = fit(mesh, base, reference, include, eye)
    exact = verify_projection(pose, base, *mesh)
    print('Closed-form bounds maximum residual vs 4096 samples', f'{exact:.7f} px',
          file=sys.stderr)
    print('Fixed x y z (m), fitted heading pitch bank (degrees), focal (px)',
          np.round(pose, 3), file=sys.stderr)
    prediction = project(pose, base, *mesh)
    error = prediction - reference
    # The print may be cropped off-centre. Fit plausible alternatives, also
    # testing a camera moved back and raised above the pilot's eye.
    hull = []
    for location in [eye, eye + [0, -.27, .15], eye + [0, -.1, .30]]:
        for dx, dy in [(0, 0), (0, 80), (0, -80), (80, 0), (-80, 0)]:
            principal = base + [dx, dy]
            alt = fit(mesh, principal, reference, include, location)
            hull.append(project(alt, principal, *mesh))
    sensitivity = np.ptp(hull, axis=0)
    centre = np.linalg.norm(error[:, :2], axis=1)
    rim = np.abs(error[:, 2:])
    test = centre.copy()
    for i in np.flatnonzero(include):
        mask = include.copy()
        mask[i] = False
        omitted = fit(mesh, base, reference, mask, eye)
        delta = project(omitted, base, *mesh)[i, :2] - reference[i, :2]
        test[i] = np.linalg.norm(delta)
    for name in ['centre', 'port', 'starboard', 'sides']:
        mask = valid & np.array([r['group'] == name for r in rows])
        if name == 'sides':
            mask = valid & ~include
        print(name, int(mask.sum()), 'median centre, held-out median, held-out max,',
              'median abs rim, largest centre span in sensitivity study, px',
              np.round([np.median(centre[mask]), np.median(test[mask]), np.max(test[mask]),
                        np.median(rim[mask]), sensitivity[mask, :2].max()], 2),
              file=sys.stderr)
    lookup = {row['id']: i for i, row in enumerate(rows)}
    for a, b in [('radioHeight', 'flapPosition'), ('torque', 'oilTemperature'),
                 ('fuelBody', 'fuelOuter')]:
        # Slopes are independent of zoom, a useful check on the side banks.
        pair = [lookup[a], lookup[b]]
        line = np.diff(np.asarray([reference, *hull])[:, pair, :2], axis=1)[:, 0]
        slope = line[:, 1] / line[:, 0]
        print(a, b, 'photo, model, model range',
              np.round([slope[0], slope[1], min(slope[1:]), max(slope[1:])], 3),
              file=sys.stderr)
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(['id', 'used', 'in_summary', 'dx_px', 'dy_px', 'drx_px', 'dry_px',
                  'centre_error_px', 'held_out_px', 'x_span_px', 'y_span_px'])
    for i, row in enumerate(rows):
        out.writerow([row['id'], int(include[i]), int(valid[i]), *(f'{v:.2f}' for v in error[i]),
                      f'{centre[i]:.2f}', f'{test[i]:.2f}',
                      *(f'{v:.2f}' for v in sensitivity[i, :2])])


if __name__ == '__main__':
    main()
