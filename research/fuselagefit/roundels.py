"""Cross-check wing and fuselage markings in calibrated cameras."""
import argparse
from survey import Mesh, fit, np, project, rms
from plates import (wn334, wn334_bottom, vz749, vz757, tanks, vz762, deck132, vz782,
                    vw885, vz796, vz753, vz751, vw870, vz749_deck)
from scipy.optimize import least_squares

# Pixel extrema of the dark outer ring, in the unrotated original scans.
# The port pitot crosses the ring on WN334 so its bottom edge is less certain.
LOWER = [
    (wn334_bottom, -1, [250., 287., 93., 130.]),
    (wn334_bottom, 1, [271., 304., 481., 506.]),
    (wn334, -1, [450., 525., 258., 276.]),
    (vz757, 1, [629., 696., 208., 233.]),
    (vz749, 1, [722., 778., 623., 644.]),
]

# The upper dark ring blends into the deck paint. Use the white ring,
# assuming the two-thirds ratio in the game's roundel function.
UPPER = [
    (tanks, -1, [302., 323., 123., 141.]),
    (tanks, 1, [365., 388., 378., 395.]),
    (vz762, 1, [545., 579., 597., 607.]),
    (deck132, -1, [147., 175., 238., 251.]),
    (deck132, 1, [507., 538., 311., 324.]),
    (vz782, 1, [407., 435., 235., 248.]),
]

BODY = [
    (wn334, -1, [647, 722, 192, 263]),
    (vw885, 1, [400, 462, 158, np.nan]),
    (vz796, 1, [430, 479, 282, 342]),
    (vz753, -1, [497, 554, 314, np.nan]),
    (vz757, 1, [393, 455, 200, 257]),
    (vz751, -1, [629, 701, 207, 277]),
    (vw870, 1, [354, 415, 276, 334]),
    (vz762, 1, [363, 415, 486, 537]),
    (deck132, 1, [270, 310, 241, 295]),
    (vz782, 1, [239, 282, 149, 192]),
    (vz749_deck, 1, [255, 293, 177, 223]),
    (vz749, 1, [496, 550, 609, 658]),
]

THETA = np.arange(256)*(2.*np.pi/256)
CIRCLE = np.column_stack((np.cos(THETA), np.sin(THETA)))


def extent(points, view, p):
    u, v = project(points, view, p).T
    return np.array([u.min(), u.max(), v.min(), v.max()])


def support(loft, view, side, p, chart):
    # The shader reads a circle in (abs(x),y) on the skin.
    x, y = (chart[:2] + chart[2]*CIRCLE).T
    points = np.column_stack((side*x, y, loft(side*x, y, gaps=True)))
    # Omit portions intersecting physical gaps around moving control surfaces.
    valid = np.isfinite(points[:, 2])
    if valid.mean() < .90:
        raise ValueError(f'Ring extends off the wing at {chart}')
    return extent(points[valid], view, p)


# Film observations at unambiguous endpoints and joins of painted strokes.
# Each tuple gives letter index, stroke coordinates from engine/lettering.cpp,
# and the estimated pixel centre. All cameras are fixed before reading ink.
SERIALS = [
    (vz749, 1, [
        (0, 0, 10, 741, 647), (0, 3, 0, 705, 647), (0, 6, 10, 731, 653),
        (1, 0, 10, 728, 658), (1, 6, 10, 721, 663),
        (1, 0, 0, 696, 654), (1, 6, 0, 687, 660),
        (2, 0, 10, 716, 667), (2, 6, 10, 707, 673), (2, .8, 0, 683, 666),
        (3, 4.6, 0, 668, 676), (3, 4.6, 10, 698, 681),
        (4, 1.7, 0, 659, 684), (4, 4, 0, 655, 685), (4, 1.5, 10, 690, 685)
    ]),
    (wn334_bottom, -1, [
        (0, 0, 10, 287, 134), (0, .9, 0, 262, 136), (0, 3, 5.3, 276, 142),
        (0, 5.1, 0, 262, 146), (0, 6, 10, 287, 151),
        (1, 0, 0, 263, 156), (1, 0, 10, 288, 157),
        (1, 6, 0, 263, 169), (1, 6, 10, 288, 170),
    ]),
]

# Centres of the corresponding filled stencil strokes in naval.glsl.
# The atlas uses a 10-unit cap height with no added round-pen expansion.
NAVAL = np.array([
    [.42, 9.42], [3, .83], [5.58, 9.42],
    [.6, 9.42], [5.4, 9.42], [.6, .58], [5.4, .58],
    [.6, 9.42], [5.4, 9.42], [.95, .58],
    [4.4, .58], [4.27, 9.42],
    [1.73, .58], [4.2, .58], [1.76, 9.42],
])


def serials(loft, cameras):
    baseline = [3.62, .52]
    for plate, side, marks in SERIALS:
        # word() has a pitch of 8.9 units. Letter centres are (3,5) and
        # the reference pen extends .86 units above and below the characters.
        n, a, b, u, v = np.array(marks).T
        def residual(q, naval=False):
            step = q[1]/(10. if naval else 10.+2.*.86)
            pitch = 7.60 if naval else 8.9
            abscissa, ordinate = NAVAL.T if naval else (a, b)
            x = q[0] - (pitch*(n-2) + abscissa-3)*step
            y = side*(ordinate-5)*step
            pos = np.column_stack((side*x, y, loft(side*x, y)))
            uv = project(pos, plate.view, cameras[plate.label])
            return (uv-np.column_stack((u, v))).ravel()
        fit = least_squares(residual, [3.2, .60], loss='soft_l1', f_scale=2.).x
        print(f'{plate.label} serial x={fit[0]:.3f} height={fit[1]:.3f},'
              f' per-coordinate RMS px {rms(residual(baseline)):.2f} -> {rms(residual(fit)):.2f},'
              f' fixed 3.20 x .60 gives {rms(residual([3.2, .60])):.2f}')
        if plate is vz749:
            print(f'VZ749 filled stencil at 3.20 x .60 gives {rms(residual([3.2, .60], True)):.2f}')


def run(mesh, cameras, upper, observations, nfit):
    loft = mesh.chart(2, [0, 1, 2], 1 if upper else -1)
    outer = np.array([1., 1., 2./3. if upper else 1.])
    original = np.array([5.31, .094, .6096])
    installed = [4.32, -.111, .435] if upper else [4.76, .118, .396]
    residuals = []
    for plate, side, observed in observations:
        p = cameras[plate.label]
        def residual(q, side=side, view=plate.view, p=p, target=np.array(observed)):
            return support(loft, view, side, p, outer*q) - target
        residuals.append(residual)
    bounds = ([3.75, -.35, .25], [5.50, .35, .65])
    joint = lambda q: np.concatenate([r(q) for r in residuals[:nfit]])
    check = lambda q: np.concatenate([r(q) for r in residuals[nfit:]])
    candidate = least_squares(joint, [4.85, .01, .4], loss='soft_l1', f_scale=3., bounds=bounds).x
    print('Upper white edge' if upper else 'Lower outer edge')
    print('                       |x|      y       radius   diameter (in)    RMS px old / joint')
    for i, (r, (plate, side, _)) in enumerate(zip(residuals, observations)):
        if i == nfit:
            print('Excluded from joint fit')
        q = least_squares(r, candidate, bounds=bounds).x
        print(f'{plate.label:13s} {side:+d}   {q[0]:6.3f} {q[1]:7.3f}    {q[2]:6.3f}'
              f'       {2*q[2]/.0254:5.1f}            {rms(r(original)):5.2f} {rms(r(candidate)):5.2f}')
    print(f'Joint estimate {candidate}, diameter {2*candidate[2]/.0254:.1f} in')
    print(f'Initial RMS px {rms(joint(original)):.3f} -> {rms(joint(candidate)):.3f}')
    print(f'Additional RMS px {rms(check(original)):.3f} -> {rms(check(candidate)):.3f}')
    print(f'Installed chart {installed}, initial RMS px {rms(joint(installed)):.3f},'
          f' additional RMS px {rms(check(installed)):.3f}')
    print('Additional checks, model minus scan px in order left right top bottom')
    print('  baseline ', np.round(check(original), 1))
    print('  candidate', np.round(check(candidate), 1))
    if not upper:
        serials(loft, cameras)


def fuselage(mesh, cameras):
    loft = {side: mesh.chart(0, [1, 2, 0], side) for side in (-1, 1)}
    original = [-1.78, .322, .4572]
    raised = [-1.78, .425, .4572]
    bounds = ([-2.2, .18, .32], [-1.42, .49, .53])
    residuals = []
    print('Fuselage     y      z    radius     RMS px old / raised')
    for plate, side, observed in BODY:
        p = cameras[plate.label]
        def residual(q, side=side, view=plate.view, p=p, target=np.array(observed)):
            yz = q[:2] + q[2]*CIRCLE
            points = np.column_stack((loft[side](*yz.T), yz))
            return (extent(points, view, p)-target)[np.isfinite(target)]
        q = least_squares(residual, original, bounds=bounds).x
        print(f'{plate.label:11s} {q[0]:6.3f} {q[1]:5.3f} {q[2]:5.3f}'
              f'       {rms(residual(original)):6.2f} {rms(residual(raised)):6.2f}')
        residuals.append(residual)
    for rows in (residuals[:-2], residuals[-2:]):
        def combined(q):
            return np.concatenate([r(q) for r in rows])
        print(f'  Combined {len(rows)} rings, RMS px'
              f' {rms(combined(original)):.3f} -> {rms(combined(raised)):.3f}')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('mesh')
    cli.add_argument('--library', default='build-fuselagefit/profile.so')
    args = cli.parse_args()
    mesh = Mesh(args.mesh, args.library)
    subjects = {plate.label: plate for plate, _, _ in LOWER + UPPER + BODY}
    cameras = {label: fit(mesh, plate) for label, plate in subjects.items()}
    run(mesh, cameras, False, LOWER, 4)
    run(mesh, cameras, True, UPPER, 3)
    fuselage(mesh, cameras)
