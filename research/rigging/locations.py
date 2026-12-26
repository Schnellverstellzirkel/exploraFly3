"""Estimate mounting stations from WN334 and VZ788 photographs.

No images are required. The table contains hand-read pixel landmarks from
https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg (648 x 564). Body positions
are the corresponding points on the game loft. Approximate centre of projection,
a single focal length and a pinhole are adequate for rejecting whole-metre
mistakes. The second check uses a folded wing from
https://aviadejavu.ru/Images6/MY/MY98-9/13-6.jpg (1140 x 522).
"""

import numpy as np
from scipy.optimize import least_squares


def project(p, points):
    heading, pitch, roll, focal, distance, cx, cy = p
    r = np.array([np.cos(heading), -np.sin(heading), 0])
    f = np.array([np.sin(heading) * np.cos(pitch),
                  np.cos(heading) * np.cos(pitch), np.sin(pitch)])
    u = np.cross(r, f)
    c, s = np.cos(roll), np.sin(roll)
    view = np.asarray(points) @ np.column_stack((c * r - s * u, -s * r - c * u, f))
    return np.array([cx, cy]) + focal * view[..., :2] / (distance + view[..., 2:])


anchors = np.array([
    # spinner tip, tail, main wing tips, tailplane tips, flap ends at the fold
    [0, 5.750, 0, 48, 282],
    [0, -7.128, .09, 599, 339],
    [-6.706, .21, -.255, 258, 17],
    [6.706, .21, -.255, 297, 550],
    [-3.06, -6.125, .665, 573, 186],
    [3.06, -6.125, .665, 564, 427],
    [-2.65, -1.41, -.65, 339, 213],
    [2.65, -1.41, -.65, 343, 419],
])

targets = [
    # u, v, assumed body height
    ('port T', 569, 252, .20),
    ('starboard T', 565, 391, .20),
    ('pressure head', 268, 112, -.68),
    ('downward ID', 449, 333, -.69),
    ('port canoe tip', 355, 233, -.67),
    ('starboard canoe tip', 357, 406, -.67),
]


def fit(selected):
    def residual(p):
        return (project(p, selected[:, :3]) - selected[:, 3:]).ravel()
    initial = [1.1, 1, -.45, 1640, 37, 292, 310]
    bounds = ([.4, .45, -1.5, 550, 13, 220, 220],
              [2.7, 1.49, 1.5, 8000, 175, 380, 380])
    p = least_squares(residual, initial, bounds=bounds, loss='soft_l1', f_scale=4).x
    return p, np.sqrt(np.mean(np.square(residual(p))))


def mount(p, x, y, z):
    # Intersect the reference sight line with a plane of known height.
    return least_squares(lambda xy: project(p, [*xy, z]) - [x, y], [0, 0]).x


def folded_check():
    # A homography inverts the perspective on the folded port panel.
    # Anchor the fold and end-cap corners and the inner aileron break.
    uv = np.array([[267, 300], [472, 315], [433, 61], [540, 61], [500, 225]])
    xy = np.array([[2.65, 1.34], [2.65, -1.41], [6.175, .90],
                   [6.175, -.63], [3.82, -1.268]])

    def unproject(h, points):
        mapped = np.c_[points, np.ones(len(points))] @ np.append(h, 1.).reshape(3, 3).T
        return mapped[:, :2] / mapped[:, 2:]

    def solve(indices):
        initial = [.002, -.013, 5, -.014, .001, 4, 0, 0]
        return least_squares(lambda h: (unproject(h, uv[indices]) - xy[indices]).ravel(),
                             initial).x

    indices = np.arange(len(uv))
    h = solve(indices)
    print('VZ788 folded port panel')
    print(f'Per-coordinate RMS on anchors {np.sqrt(np.mean((unproject(h, uv) - xy)**2)):.3f} m')
    # The targets are independent of the fit. Use the base of the
    # stem here. Its head stands clear of the wing by about 20 cm.
    targets = [[434, 155], [443, 158]]
    def location(h):
        roundel, probe = unproject(h, targets)
        return np.array([roundel, probe, probe - roundel])

    sample_all = np.array([location(solve(np.delete(indices, i))) for i in indices])
    for j, label in enumerate(('roundel centre', 'pressure probe base', 'probe offset')):
        position = location(h)[j]
        sample = sample_all[:, j]
        print(f'{label:20}', end='')
        for value, axis in zip(position, sample.T):
            print(f' {value:.3f} [{axis.min():.3f}, {axis.max():.3f}]', end='')
        print()
    # Only an approximate scale check. The tube runs in the chordwise
    # direction and its tips are at nearly the same stand-off height.
    approximate = unproject(h, [[416, 143], [435, 143]])
    print(f'Tube length in the wing plane {abs(np.diff(approximate[:, 1])[0]):.3f} m')


if __name__ == '__main__':
    camera, rms = fit(anchors)
    print(f'Per-coordinate RMS on anchors {rms:.2f} px')
    print('Median [min, max] in metres over leave-one-out fits, varying Z by ±10 cm')
    poses = [fit(np.delete(anchors, i, axis=0))[0] for i in range(len(anchors))]
    for tag, x, y, z in targets:
        samples = np.array([mount(p, x, y, z + dz)
                            for p in poses for dz in (-.1, 0, .1)])
        print(f'{tag:20}', end='')
        for axis in samples.T:
            print(f' {np.median(axis):.2f} [{axis.min():.2f}, {axis.max():.2f}]', end='')
        print()
    print('WN334 projected lens centres, diameter of 102 mm bezel')
    for name, point in [('amber', [0., -3.718, -.705]), ('ruby', [-.064, -3.84, -.684]),
                        ('emerald', [.064, -3.84, -.684])]:
        diameter = project(camera, point + np.array([[0, -.051, 0], [0, .051, 0]]))
        centre = project(camera, point)
        print(f'{name:20} {centre[0]:.1f} {centre[1]:.1f} {np.linalg.norm(np.diff(diameter, axis=0)):.1f} px')
    folded_check()
