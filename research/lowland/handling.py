"""Estimate local wheel-loader movements on traversable parts of a gravel yard."""

import numpy as np
from scipy import ndimage as ndi
from scipy.spatial import cKDTree


def manoeuvres(routes, clearance, road, heights, slope, traffic):
    # Depart a haul route in either direction. A constant-radius turn
    # followed by a tangent run models one leg toward a stockpile.
    if not routes:
        return
    network = cKDTree(np.concatenate(routes))
    # Local clearance maxima supply candidate loading bays. Several
    # vehicles can share a bay even when approaching from different sides.
    space = ndi.gaussian_filter(np.maximum(0., clearance - 3. * slope), 1.5)
    bays = (space >= 7.) & (space == ndi.maximum_filter(space, size=35))
    distance = ndi.distance_transform_edt(~bays) if bays.any() else np.full(space.shape, 100.)
    lengths = np.arange(0., 45.)
    bends = np.array(np.meshgrid([7., 13., 22., 31.], [.43, .83, 1.23, 1.79],
                                 [-1., 1.], [-1., 1.])).reshape(4, -1, 1)
    radius, limit, turn, direction = bends
    angle = np.minimum(lengths / radius, limit)
    remainder = lengths - radius * angle
    along = direction * (radius * np.sin(angle) + remainder * np.cos(angle))
    across = turn * (radius * (1. - np.cos(angle)) + remainder * np.sin(angle))
    poses = []
    for route in routes:
        # Primary routes are sampled at about 8 points per metre.
        for i in range(32, len(route) - 16, 8 * 7):
            vector = route[i + 8] - route[i - 8]
            axis = vector / np.maximum(.01, np.linalg.norm(vector))
            normal = [-axis[1], axis[0]]
            trial = route[i] + along[..., None] * axis + across[..., None] * normal
            points = np.moveaxis(trial, -1, 0)
            free = ndi.map_coordinates(clearance, points, order=1)
            public = ndi.map_coordinates(road, points, order=1)
            valid = np.logical_and.accumulate((free >= 1.7) & (public > 6.), axis=1)
            if not valid[:, 10].any():
                continue
            # A useful loading pass approaches rising material. Stop the
            # wheels on level ground with working space ahead of the bucket.
            tail = ((direction * np.cos(angle))[..., None] * axis +
                    (turn * np.sin(angle))[..., None] * normal)
            ahead = points + 4.5 * np.moveaxis(tail, -1, 0)
            rise = ndi.map_coordinates(heights, ahead, order=1)
            rise -= ndi.map_coordinates(heights, points, order=1)
            grade = ndi.map_coordinates(slope, points, order=1)
            gap, _ = network.query(trial)
            valid &= (lengths >= 10.) & (gap > 4.)
            if not valid.any():
                continue
            merit = np.minimum(1.6, rise) + .13 * np.minimum(11., gap) - 3.2 * grade
            merit -= .017 * lengths + .52 * np.abs(free - 2.4)
            merit[rise < .47] = -np.inf
            bay = ndi.map_coordinates(distance, points, order=1, cval=100.)
            staging = 2.45 - .21 * bay - .012 * lengths - 4.1 * grade
            staging[free < 6.] = -np.inf
            merit = np.maximum(merit, staging)
            merit[~valid] = -np.inf
            for k, last in enumerate(np.argmax(merit, axis=1)):
                if merit[k, last] > 1.17:
                    path = trial[k, :last + 1]
                    poses.append((merit[k, last], path))
                    # Alternative passes disturb a broader surface than
                    # the two wheel lines of a recent approach.
                    np.add.at(traffic, tuple(np.rint(path).astype(int).T), .1 * merit[k, last])

    # Prefer different parts of the working face. Repeated passes to the
    # same point would fabricate a full network of parallel tyre tracks.
    taken = []
    for _, path in sorted(poses, key=lambda a: -a[0]):
        def overlap(other):
            same = np.linalg.norm(path[-1] - other[-1])
            apart = np.linalg.norm(path[0] - other[0])
            return apart < 8. or (same < 16. and (same > 4. or apart < 24.))
        if not any(map(overlap, taken)):
            taken.append(path)
            yield path


def loaders(routes, clearance, road, heights, slope):
    points, axes, weights = [], [], []
    traffic = np.zeros_like(heights)
    for path in manoeuvres(routes, clearance, road, heights, slope, traffic):
        positions = np.arange(len(path))
        along = np.linspace(0., positions[-1], 6 * positions[-1] + 1)
        p = np.column_stack([np.interp(along, positions, a) for a in path.T])
        t = np.gradient(p, axis=0)
        t /= np.maximum(.001, np.linalg.norm(t, axis=1, keepdims=True))
        points.append(p)
        axes.append(np.column_stack([-t[:, 1], t[:, 0]]))
        weights.append(np.minimum(np.minimum(along / 5., (along[-1] - along) / 3.5), 1.))
    if not points:
        return None, traffic
    # Near joins the closest signed offset can switch sides in one texel.
    # Blur the repeated passes together and retain only isolated treads.
    for i, trace in enumerate(points):
        others = cKDTree(np.concatenate(routes + points[:i] + points[i + 1:]))
        separation, _ = others.query(trace)
        weights[i] *= np.clip((separation - 1.7) / 3.3, 0., 1.)
    traffic = np.log1p(ndi.gaussian_filter(traffic, 1.35))
    traffic = np.tanh(.53 * traffic)
    print('Loader approaches', len(points), 'metres', sum((len(p) - 1) // 6 for p in points))
    traces = cKDTree(np.concatenate(points)), np.concatenate(axes), np.concatenate(weights)
    return traces, traffic
