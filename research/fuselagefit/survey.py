"""Airframe silhouette survey from numerical annotations. Does not read images."""
from dataclasses import dataclass
import argparse
import ctypes
import os
for var in ['OPENBLAS_NUM_THREADS', 'OMP_NUM_THREADS', 'MKL_NUM_THREADS']:
    os.environ[var] = '1'
import numpy as np
from scipy.optimize import least_squares


class Mesh:
    def __init__(self, path, lib):
        with open(path, 'rb') as f:
            nv, ni = np.fromfile(f, np.uint32, 2).astype(int)
            points = np.fromfile(f, np.float32, nv*4).reshape(nv, 4)
            self.xyz = points[:, :3].astype(float)
            self.mat = points[:, 3].astype(int)
            self.tri = tri = np.fromfile(f, np.uint32, ni).reshape(-1, 3)
            assert not f.read(1) and np.max(tri) < nv
        assert np.isfinite(self.xyz).all()
        edges = np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]])
        self.edges = np.unique(np.sort(edges, 1), axis=0)
        self.groups = {}
        native = ctypes.CDLL(lib)
        self.scan = native.envelope_active
        self.surface = native.chart_surface
        doubles = np.ctypeslib.ndpointer(np.float64, flags='C_CONTIGUOUS')
        ids = np.ctypeslib.ndpointer(np.uint32, flags='C_CONTIGUOUS')
        i = ctypes.c_int
        self.scan.argtypes = (doubles, ids, i, i, doubles, i, i, doubles, ids)
        self.scan.restype = None
        self.surface.argtypes = (doubles, ids, i, doubles, i, i, doubles)
        self.surface.restype = None
        # The masks isolate major surfaces of the actual rest mesh. Stowed stores,
        # propellers, lamps, antennae and other projections are outside this survey.
        m = self.mat
        x, y, z = self.xyz.T
        self.group('body', m == 0)
        self.group('lip', (m == 0) & (y > 3.9))
        self.group('spinner', m == 6)
        self.group('nose', (m == 6) | ((m == 1) & (y > 3.7)))
        # The opaque sliding-hood fairing and the bow are separate from
        # transparent glazing. Isolate their chart from other painted details.
        upper = (np.abs(x) < .55) & (y > -1.65) & (y < 1.35) & (z > .95)
        canopy = (m == 15) | (m == 16) | (upper & np.isin(m, [11, 12, 13]))
        self.group('canopy', canopy)
        self.group('hull', (m == 0) | canopy)
        self.group('fin', m == 4)
        self.group('rudder', (m == 4) | (m == 0))
        self.group('finlet', m == 5)
        self.group('tail', m == 3)
        self.group('wing', m == 2)
        for side, sign in [('port', -1), ('star', 1)]:
            self.group(side + 'tip', (m == 2) & (x*sign >= 6))
            self.group(side + 'tailtip', (m == 3) & (x*sign >= 2.65))
            self.group(side + 'lower', (m == 5) & (x*sign >= 0) & (z <= .52))
            for name, material in [('wing', 2), ('tail', 3), ('pipe', 8), ('finlet', 5)]:
                self.group(side + name, (m == material) & (x*sign >= 0))

    def group(self, name, mask):
        edges = self.edges[mask[self.edges[:, 0]] & mask[self.edges[:, 1]]]
        self.groups[name] = (edges, np.unique(edges))
        if not len(edges):
            raise ValueError(f'No edges in group {name}, check material numbering')

    def at(self, uv, group, direction, coord=(), active=None):
        """Projected extreme in chosen image direction, optionally along fixed scanlines."""
        axis = int(direction in 'tb')
        sign = 1 if direction in 'rb' else -1
        edges, vertices = self.groups[group]
        if len(coord) == 0:
            index = vertices[np.argmax(sign * uv[vertices, axis])]
            if active is not None:
                active.append(np.array([[index, index]], dtype=np.uint32))
            return uv[index, axis]
        q = np.ascontiguousarray(coord, dtype=float)
        if not np.all(np.diff(q) >= 0):
            raise ValueError(f'Unsorted {group} cuts {q}')
        out = np.empty_like(q)
        winner = np.empty(len(q), dtype=np.uint32)
        self.scan(uv, edges, len(edges), 1-axis, q, len(q), sign, out, winner)
        if active is not None:
            active.append(edges[winner])
        return out

    def chart(self, material, order, sign):
        """Construct an interpolator in the marking's local UV coordinate system."""
        xyz = np.ascontiguousarray(self.xyz[:, order])
        indices = self.tri[(self.mat[self.tri] == material).all(axis=1)]
        if sign not in (-1, 1) or not len(indices):
            raise ValueError('Missing surface or invalid direction')
        def depth(u, v, gaps=False):
            q = np.ascontiguousarray(np.column_stack((u, v)), dtype=float)
            values = np.empty(len(q))
            self.surface(xyz, indices, len(indices), q, len(q), sign, values)
            if not gaps and not np.isfinite(values).all():
                raise ValueError(f'Chart leaves material {material} at {q[~np.isfinite(values)][0]}')
            return values
        return depth


# d points toward the camera. h is screen right. u is screen up.
BASES = {
    'port': ([0., -1., 0.], [0., 0., 1.], [-1., 0., 0.]),
    'star': ([0., 1., 0.], [0., 0., 1.], [1., 0., 0.]),
    'below': ([0., -1., 0.], [-1., 0., 0.], [0., 0., -1.]),
    'reverse': ([0., 1., 0.], [1., 0., 0.], [0., 0., -1.]),
    'plan': ([1., 0., 0.], [0., 1., 0.], [0., 0., 1.]),
    'above': ([0., 1., 0.], [-1., 0., 0.], [0., 0., 1.]),
    'aft': ([2**-.5, 2**-.5, 0.], [0., 0., 1.], [2**-.5, -2**-.5, 0.]),
    'front': ([-1., 0., 0.], [0., 0., 1.], [0., 1., 0.]),
}


def axes(view, angles):
    h, u, d = np.array(BASES[view])
    a, b, r = np.asarray(angles) * (np.pi/180.)
    h, d = h*np.cos(a) - d*np.sin(a), h*np.sin(a) + d*np.cos(a)
    u, d = u*np.cos(b) - d*np.sin(b), u*np.sin(b) + d*np.cos(b)
    return np.array([h*np.cos(r) + u*np.sin(r), h*np.sin(r) - u*np.cos(r), d])


def project(xyz, view, p):
    cam = xyz @ axes(view, p[3:6]).T
    return (p[:2] + cam[:, :2] * (p[2]/(1.-cam[:, 2]*p[6]))[:, None]).copy(order='C')


@dataclass
class Cut:
    group: str
    direction: str
    pixel: np.ndarray
    positions: np.ndarray
    sigma: float
    fit: bool

    def predict(self, mesh, uv, active=None, fallback=None):
        values = np.atleast_1d(mesh.at(uv, self.group, self.direction, self.positions, active))
        if not len(self.positions) or np.isfinite(values).all():
            return values
        # A scanline missing the entire component has no axial residual.
        # Its target point is outside the projected union. The nearest point
        # of that union must belong to one of the triangle edges.
        edges = mesh.groups[self.group][0]
        a, b = uv[edges[:, 0]], uv[edges[:, 1]]
        span = b-a
        length2 = np.sum(span*span, axis=1)
        axis = int(self.direction in 'tb')
        for k in np.flatnonzero(~np.isfinite(values)):
            target = np.empty(2)
            target[axis], target[1-axis] = self.pixel[k], self.positions[k]
            dot = np.sum((target-a)*span, axis=1)
            t = np.clip(np.divide(dot, length2, out=np.zeros_like(dot),
                                  where=length2 > 0.), 0., 1.)
            deltas = a + t[:, None]*span - target
            d2 = np.sum(deltas*deltas, axis=1)
            win = np.argmin(d2)
            signed = np.copysign(np.sqrt(d2[win]), deltas[win, axis])
            values[k] = self.pixel[k]+signed
            if active is not None:
                active[-1][k] = edges[win]
                i = k + sum(len(group) for group in active[:-1])
                fallback.append((i, t[win], deltas[win]/signed))
        return values

    @property
    def name(self):
        return self.group + '.' + self.direction


def mark(group, direction, value, sigma=4., fit=True):
    """Single extreme, or pairs (scanline, measured ordinate)."""
    if np.isscalar(value):
        return Cut(group, direction, np.atleast_1d(float(value)), np.array([]), sigma, fit)
    q, measurements = np.array(value, dtype=float).T
    return Cut(group, direction, measurements, q, sigma, fit)


@dataclass
class Plate:
    label: str
    view: str
    start: tuple
    cuts: list


class Silhouette:
    """Differentiate the currently active contour. Re-scan on every step."""
    def __init__(self, mesh, plate, omit=(), fixed_distance=None, stretch=1., depth_limit=.08,
                 compact=True):
        self.mesh = mesh
        self.view = plate.view
        self.p = np.array(plate.start, float)
        self.variable = np.arange(7)
        if fixed_distance is not None:
            self.p[6] = 1./fixed_distance
            self.variable = self.variable[:-1]
        self.units = np.array([10., 10., 3., 5., 5., 1., .01])[self.variable]
        self.lo = np.array([-np.inf, -np.inf, self.p[2]*.8, -40., -40., -30., 0.])[self.variable]
        self.hi = np.array([np.inf, np.inf, self.p[2]*1.2, 40., 40., 30., depth_limit])[self.variable]
        self.cuts = [c for c in plate.cuts if c.fit and c.group not in omit]
        # A fit has a fixed set of eligible vertex IDs. Internal fittings and
        # unused components cannot contribute to its silhouette. Keep original
        # IDs for edge lookup, with one shared scratch row per projected vertex.
        self.ids = None
        self.points = mesh.xyz
        if compact:
            mask = np.zeros(len(mesh.xyz), dtype=bool)
            for name in {cut.group for cut in self.cuts}:
                mask[mesh.groups[name][1]] = True
            self.ids = np.flatnonzero(mask)
            self.points = mesh.xyz[self.ids]
            self.uv = np.empty((len(mesh.xyz), 2))
        self.ord = np.concatenate([np.full(len(c.pixel), int(c.direction in 'tb'), int)
                                   for c in self.cuts])
        self.pixel = np.concatenate([c.pixel for c in self.cuts])
        self.coord = np.concatenate([c.positions if len(c.positions) else np.array([0.])
                                     for c in self.cuts])
        self.scale = np.concatenate([np.full(len(c.pixel), 1./c.sigma) for c in self.cuts])
        self.stretch = stretch
        self.active_x = None

    def residual(self, x):
        self.p[self.variable] = x
        uv = project(self.points, self.view, self.p)
        uv[:, 1] = self.p[1] + (uv[:, 1]-self.p[1])*self.stretch
        if self.ids is not None:
            self.uv[self.ids] = uv
            uv = self.uv
        active, self.fallback = [], []
        values = np.concatenate([c.predict(self.mesh, uv, active, self.fallback)
                                 for c in self.cuts])
        self.ends = np.concatenate(active)
        self.active_x = x.copy()
        return (values-self.pixel)*self.scale

    def jacobian(self, x):
        if self.active_x is None or not np.array_equal(x, self.active_x):
            self.residual(x)
        # Differentiate the camera matrix. Only the two endpoints of
        # each winning edge need projection derivatives. At vertices the
        # contour is piecewise smooth and this selects one incident edge.
        def matrix(p):
            rows = axes(self.view, p[3:6])
            return np.array([*(rows[:2] * p[2]), -rows[2] * p[6]])

        basis = np.eye(7, dtype=complex)[self.variable]
        gradient = np.stack([matrix(self.p + 1e-18j*dp).imag/1e-18 for dp in basis])
        pts = self.mesh.xyz[self.ends]
        projected = pts @ matrix(self.p).T
        projected[:, :, 2] += 1
        inv = 1./projected[:, :, 2:3]
        uv = projected[:, :, :2] * inv
        d = np.einsum('ijk,vak->ijav', pts, gradient)
        duv = (d[:, :, :2] - d[:, :, 2:3] * uv[..., None]) * inv[..., None]
        uv[:, :, 1] *= self.stretch
        duv[:, :, 1] *= self.stretch
        uv += self.p[:2]
        duv[:, :, 0, 0] += 1.
        duv[:, :, 1, 1] += 1.
        # Implicit derivative of v(q) on segment L--R. Both endpoints move.
        i = np.arange(len(pts))
        o = self.ord
        dx = uv[i, 1, 1-o]-uv[i, 0, 1-o]
        inv_dx = np.divide(1., dx, out=np.zeros_like(dx), where=np.abs(dx) > 1e-10)
        t = (self.coord-uv[i, 0, 1-o])*inv_dx
        slope = (uv[i, 1, o]-uv[i, 0, o])*inv_dx
        a = duv[i, 0, o]-slope[:, None]*duv[i, 0, 1-o]
        b = duv[i, 1, o]-slope[:, None]*duv[i, 1, 1-o]
        result = a + t[:, None]*(b-a)
        for row, w, normal in self.fallback:
            result[row] = normal @ ((1.-w)*duv[row, 0] + w*duv[row, 1])
        return result * self.scale[:, None]

    def solve(self, numeric=False):
        for scale in [4., 1.]:
            sol = least_squares(self.residual, self.p[self.variable],
                                jac='2-point' if numeric else self.jacobian,
                                bounds=(self.lo, self.hi), x_scale=self.units,
                                f_scale=scale, loss='soft_l1', max_nfev=180, ftol=1.e-7)
            self.p[self.variable] = sol.x
            if not sol.success:
                raise RuntimeError(sol.message)
        return self.p.copy()


def fit(mesh, plate, omit=(), fixed_distance=None, **kw):
    return Silhouette(mesh, plate, omit, fixed_distance, **kw).solve()


def rms(x):
    return float(np.mean(x*x)**.5)


def report(mesh, plate, p, verbose):
    uv = project(mesh.xyz, plate.view, p)
    active, fallback = [], []
    delta = [c.predict(mesh, uv, active, fallback)-c.pixel for c in plate.cuts]
    print(f'{plate.label} ({plate.view})   uv=({p[0]:.2f}, {p[1]:.2f})  {p[2]:.3f} px/m'
          f'   angles={p[3]:.2f} {p[4]:.2f} {p[5]:.2f} deg   1/D={p[6]:.5f} /m')
    if fallback:
        print(f'  Nearest-edge distance used for {len(fallback)} missed scanline(s)')
    for used in [True, False]:
        values = [d for c, d in zip(plate.cuts, delta) if c.fit == used]
        if values:
            e = np.concatenate(values)
            print(f'  {"fit" if used else "held"} {len(e):3d}  RMS {rms(e):6.2f} px, '
                  f'median |e| {np.median(abs(e)):5.2f} px, '
                  f'p95 |e| {np.percentile(abs(e), 95):5.2f} px')
    if verbose:
        print('  * calibration   - held out   model minus observed, px')
        for c, d in zip(plate.cuts, delta):
            print(f'  {"*" if c.fit else "-"}{c.name:15s}', ' '.join(f'{v:5.1f}' for v in d))


def main():
    from plates import plates, validation, upper, vz749_deck, SIZES
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('mesh')
    ap.add_argument('--library', default='build-fuselagefit/profile.so')
    ap.add_argument('--verbose', action='store_true')
    ap.add_argument('--only', action='append')
    ap.add_argument('--distance', type=float)
    ap.add_argument('--sections', action='store_true')
    ap.add_argument('--camera-dir', help='Write physical cameras for the optional native renderer')
    args = ap.parse_args()
    mesh = Mesh(args.mesh, args.library)
    if args.sections:
        from sections import sections
        sections(mesh)
    for plate in plates + validation + upper + [vz749_deck]:
        if not args.only or plate.label in args.only:
            p = fit(mesh, plate, fixed_distance=args.distance)
            report(mesh, plate, p, args.verbose)
            if args.camera_dir:
                path = os.path.join(args.camera_dir, plate.label+'.txt')
                with open(path, 'w') as f:
                    print(*SIZES[plate.label], *p[:3], p[6], file=f)
                    np.savetxt(f, axes(plate.view, p[3:6]))


if __name__ == '__main__':
    main()
