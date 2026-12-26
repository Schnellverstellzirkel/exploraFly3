#!/usr/bin/env python3
"""Infer grazing and silage infrastructure. All coordinates in local island metres.
NIBIO AR50, Kartverket DOM/DTM and road, tree and building reconstructions.
See README for terms and qualifications. No screen data are inputs.
"""
from pathlib import Path
import hashlib
import math
import struct
import sys
import xml.etree.ElementTree as ET

import numpy as np
from scipy import ndimage as ndi
from scipy.spatial import cKDTree
import shapely as sh
from shapely import LineString, Point, Polygon

ROOT = Path(".cache/plots")
ORIGIN = np.array([2800., 1000.])
REGION = np.array([379200., 6845000.])
N = 4096
SCRATCH = ROOT / "work"


def grid(name, dtype):
    return np.memmap(ROOT / (name + ".bin"), mode="r", dtype=dtype, shape=(N, N))


def ar50(path=ROOT / "nibio/stryn.gml"):
    data = ET.parse(path).getroot()
    if data.attrib["numberReturned"] != data.attrib["numberMatched"]:
        raise ValueError("Incomplete WFS response")
    items, digests = {}, {}
    for feature in data.findall("{*}member/{*}AR50"):
        code = int(feature.findtext("{*}jordbruk"))
        if code == 98:
            continue
        label = int(feature.findtext("{*}lokalid"))
        if code not in (24, 25) or label in items:
            raise ValueError("Unknown or duplicate agriculture record")
        shapes = []
        checksum = hashlib.sha256(struct.pack("<ii", code, label))
        for poly in feature.findall(".//{*}Polygon"):
            if poly.attrib["srsName"].split(":")[-1] != "25832":
                raise ValueError("Expected UTM32N")
            rings = []
            for part in poly.findall(".//{*}posList"):
                raw = np.fromstring(part.text, sep=" ", dtype="<f8").reshape(-1, 2)
                checksum.update(struct.pack("<i", len(raw)))
                checksum.update(raw.tobytes())
                rings.append(raw - REGION)
            shapes.append(Polygon(rings[0], rings[1:]))
        union = sh.union_all(shapes)
        if not union.is_valid or union.is_empty:
            raise ValueError("Invalid AR50 polygon")
        items[label] = (code, union)
        digests[label] = checksum.digest()
    if not items:
        raise ValueError("No farm records")
    digest = hashlib.sha256(b"".join(digests[i] for i in sorted(items))).hexdigest()
    if digest != "f6f3bda589bb76e8718e9c0e1746e390c4e8fdaec11c8daf4129f7c73faaccb0":
        raise ValueError(f"Check revised AR50 farm geometry {digest}")
    return dict(sorted(items.items()))


def coverage(poly):
    left, bottom, right, top = np.asarray(poly.bounds) - np.tile(ORIGIN, 2)
    x = np.arange(max(0, math.floor(left)), min(N, math.ceil(right)))
    y = np.arange(max(0, math.floor(bottom)), min(N, math.ceil(top)))
    xx, yy = x + ORIGIN[0] + .5, y + ORIGIN[1] + .5
    mask = sh.contains_xy(poly, xx[None, :], yy[:, None])
    return mask, np.s_[y[0]:y[-1]+1, x[0]:x[-1]+1], xx, yy


def diagnostics():
    height, canopy = grid("height", "f4"), grid("canopy", "f4")
    grass = grid("farms", "u1")
    print("face code  m²  usable≤.4m  managed m²   height     canopy quartiles   slope quartiles")
    for item, (code, poly) in ar50().items():
        mask, section, _, _ = coverage(poly)
        h = height[section]
        grade = np.hypot(*np.gradient(ndi.gaussian_filter(h, 2.)))
        bare = mask & (h > 34.8) & (canopy[section] < .4)
        print(item, code, int(mask.sum()), int(bare.sum()), round(grass[section][mask].sum()/255),
              np.round(np.percentile(h[mask], [10, 90]), 1),
              np.round(np.percentile(canopy[section][mask], [25, 50, 75]), 2),
              np.round(np.percentile(grade[bare], [25, 50, 75]), 2))


def outline(mask, x, y):
    """Trace cell boundaries using the metre grid. Keep interior faces."""
    mask = np.pad(mask, 1)
    j, i = np.nonzero(np.diff(mask, axis=0))
    k, m = np.nonzero(np.diff(mask, axis=1))
    a = np.stack((i-1, j), axis=-1)
    b = np.stack((m, k-1), axis=-1)
    lines = np.concatenate((np.stack((a, a+[1, 0]), axis=1),
                            np.stack((b, b+[0, 1]), axis=1)))
    offset = np.array([x[0] - .5, y[0] - .5])
    result = []
    for poly in sh.get_parts(sh.polygonize(sh.linestrings(lines + offset))):
        if poly.area < 80:
            continue
        p = poly.representative_point()
        if mask[int(p.y-offset[1])+1, int(p.x-offset[0])+1]:
            result.append(poly)
    return sh.union_all(result)


def rectangle(x, y, angle, length, width, *_):
    sx, sy = math.cos(angle), math.sin(angle)
    u = np.array([sx, sy]) * length * .5
    v = np.array([-sy, sx]) * width * .5
    return Polygon(np.array([x, y]) + np.array([-u-v, u-v, u+v, -u+v]))


def routes(*names):
    rows = []
    for name in names:
        with (Path(".cache/lanes") / (name + ".tsv")).open() as source:
            for line in source:
                x, y, u, v, w, kind = line.split()
                x, y, u, v, w = map(float, (x, y, u, v, w))
                if (max(x, u) <= 2700 or min(x, u) >= 6996 or
                        max(y, v) <= 900 or min(y, v) >= 5196):
                    continue
                rows.append((x, y, u, v, w, kind))
    geometry = sh.linestrings(np.array([r[:4] for r in rows]).reshape(-1, 2, 2))
    return geometry, np.array([.5*r[4] for r in rows]), np.array([r[5] for r in rows])


def pin(points):
    """Quantize before checking any spatial relationships."""
    return ORIGIN + np.rint((np.asarray(points) - ORIGIN) * 16.) / 16.


def lengths(points):
    return np.linalg.norm(np.diff(points, axis=0), axis=1)


class Survey:
    def __init__(self):
        self.height = grid("height", "f4")
        self.canopy = grid("canopy", "f4")
        self.grass = grid("farms", "u1")
        self.map = ar50()
        vertices = np.memmap(ROOT / "ground.bin", mode="r", dtype="<f4")
        order = int(math.sqrt(len(vertices)))
        self.z = vertices.reshape(order, order)
        self.step = 4100. / (order-1)
        self.select = sh.box(*(ORIGIN+28), *(ORIGIN+N-28))
        self.arable = sh.union_all([p for code, p in self.map.values() if code == 24])
        self.grazing = sh.union_all([p for code, p in self.map.values() if code == 25])
        roofs = np.loadtxt(".cache/villages/olden.tsv")
        footprints = np.loadtxt(".cache/villages/entry.tsv")
        buildings = [rectangle(*row) for row in [*roofs, *footprints]]
        self.barns = roofs[np.isin(roofs[:, 7], [241, 231, 239])]
        self.buildings = sh.union_all(buildings)
        sh.prepare(self.buildings)
        self.roads, self.radii, kinds = routes("olden-metric", "driveways")
        self.arterial = np.isin(kinds, ["highway", "paved"])
        self.heavy = sh.STRtree(self.roads[self.arterial])
        self.network = sh.STRtree(self.roads)
        self.motor = ~np.isin(kinds, ["trail", "walk"])
        self.access = self.roads[self.motor & ~np.isin(kinds, ["highway"])]
        self.source = sh.STRtree(self.access)
        self.runoff, widths, _ = routes("olden-runoff")
        self.flood = sh.union_all(sh.buffer(self.runoff, widths+.5, quad_segs=2))
        self.river = sh.STRtree(self.runoff)
        self.road = sh.union_all(sh.buffer(self.roads, self.radii, quad_segs=3))
        self.forbidden = sh.union_all([self.buildings.buffer(2.), self.road.buffer(1.7),
                                      self.flood.buffer(1.8)])
        self.seed = np.loadtxt(".cache/crowns/olden.tsv", usecols=(0, 1, 3, 4))
        self.trees = cKDTree(self.seed[:, :2], leafsize=32)
        self.cores = np.loadtxt(ROOT / "farm-cores.tsv")
        self.observations = cKDTree(self.cores[:, :2] + ORIGIN)
        self.trunk = np.max(self.seed[:, 3])
        self.obstacles = self.buildings.union(self.flood)
        sh.prepare(self.obstacles)
        sh.prepare(self.forbidden)

    def mesh(self, points):
        x, y = ((np.asarray(points)-ORIGIN) / self.step).T
        a, b = np.floor(x).astype(int), np.floor(y).astype(int)
        x, y = x-a, y-b
        z = self.z
        return (z[b, a]*(1.-np.maximum(x, y)) + z[b+1, a+1]*np.minimum(x, y)
                + z[b, a+1]*np.maximum(x-y, 0) + z[b+1, a]*np.maximum(y-x, 0))

    def height_at(self, p):
        # The final in-game anchor uses the actual terrain mesh. These are
        # independent 1 m samples used to reject unsuitable sites.
        return ndi.map_coordinates(self.height, (np.asarray(p)-ORIGIN-.5).T, order=1)

    def canopy_at(self, p):
        return ndi.map_coordinates(self.canopy, (np.asarray(p)-ORIGIN-.5).T, order=1)

    def trunk_clear(self, pts, margin):
        # A half-metre sample pitch needs under 6 cm additional clearance
        # at a half-metre exclusion radius. Refine near trees with full disks.
        d, i = self.trees.query(pts, distance_upper_bound=margin+self.trunk+.25)
        near = d < margin+self.trunk+.25
        if not np.any(near):
            return True
        subset = pts[near]
        entries = self.trees.query_ball_point(subset, r=margin+self.trunk+.25)
        for p, hits in zip(subset, entries):
            rows = self.seed[hits]
            if np.any(np.linalg.norm(rows[:, :2]-p, axis=1) < np.hypot(margin+rows[:, 3], .25)):
                return False
        return True

    def valid(self, line):
        if self.forbidden.intersects(line) or not self.select.contains(line):
            return False
        pts = sh.get_coordinates(sh.segmentize(line, .5))
        return self.trunk_clear(pts, .5)

    def range_map(self, code, poly):
        mask, section, xx, yy = coverage(poly)
        h = self.height[section]
        grade = np.hypot(*np.gradient(ndi.gaussian_filter(h, 2.)))
        growth = self.canopy[section]
        about = ndi.uniform_filter((growth > .55).astype(np.float32), size=7)
        pasture = (growth < .62) & (grade < .50) & (h > 35.)
        mask &= (about < .22) & (ndi.gaussian_filter(pasture.astype(np.float32), 2) > .76)
        core = outline(mask, xx, yy)
        core = core.intersection(poly).intersection(self.select)
        core = core.difference(self.forbidden.buffer(1.35))
        # Smooth centimetric notches before thinning to straight tensioned spans.
        clean = core.buffer(-6.0).buffer(4.0)
        for part in sh.get_parts(clean):
            if part.area < 1600:
                continue
            hull = Polygon(part.exterior)
            if hull.intersects(self.forbidden):
                continue
            yield hull


def left(u):
    return np.array([-u[1], u[0]])


def clean_loop(survey, shape):
    """Preserve the ring topology while reducing short tensioning runs."""
    for eps in (6.2, 4.5, 3.1, 2., 1.):
        poly = sh.orient_polygons(shape.simplify(eps))
        pts = pin(poly.exterior.coords[:-1])
        while len(pts) > 3:
            delta = np.roll(pts, -1, axis=0)-pts
            length = np.linalg.norm(delta, axis=1)
            t = delta / np.maximum(length[:, None], 1.e-6)
            turns = (t*np.roll(t, 1, axis=0)).sum(axis=1)
            spans = np.minimum(length, np.roll(length, 1))
            candidates = np.where((spans < 2.85) | (turns < -.46))[0]
            candidates = sorted(candidates, key=lambda i: (turns[i], spans[i], i))
            for i in candidates:
                a, b = pts[i-1], pts[(i+1) % len(pts)]
                edge = LineString([a, b])
                if Point(pts[i]).distance(edge) > 9. or not survey.valid(edge):
                    continue
                pts = np.delete(pts, i, 0)
                break
            else:
                break
        final = Polygon(pts)
        if (final.is_valid and final.area > 1500 and np.min(length) > 1.95 and
                np.min(turns) > -.72 and survey.valid(final.exterior)):
            return pts
    return None


def gate_candidates(survey, loop):
    """Fit a real width opening facing an unobstructed route."""
    field = Polygon(loop)
    aa, bb = loop, np.roll(loop, -1, axis=0)
    candidates, starts = [], []
    for edge, (a, b) in enumerate(zip(aa, bb)):
        length = np.linalg.norm(b-a)
        if length < 10.4:
            continue
        u = (b-a)/length
        for d in np.linspace(5.2, length-5.2, 2+int((length-10.4)/1.8)):
            candidates.append(a+d*u)
            starts.append((edge, u))
    if not candidates:
        return
    points = sh.points(candidates)
    nearest, dist = survey.source.query_nearest(points, all_matches=False, return_distance=True)
    links = survey.access[nearest[1]]
    ends = sh.get_point(sh.shortest_line(points[nearest[0]], links), 1)
    for (i, _), endpoint, distance in zip(nearest.T, ends, dist):
        if distance > 23 or distance < 3.:
            continue
        edge, u = starts[i]
        p, q = candidates[i], np.array(endpoint.coords[0])
        v = left(u)
        angle = (p-q) @ v / distance
        if angle < .8:
            continue
        # Clear an approach directly from the drivable road, with both
        # margins of the gate and a straight extension inside the paddock.
        access = LineString([q, p, p+v*5.])
        if (not field.contains(Point(p+v*5.)) or
                survey.obstacles.intersects(access.buffer(2.4))):
            continue
        path = sh.get_coordinates(sh.segmentize(access, .5))
        if not survey.trunk_clear(path, 2.4):
            continue
        rise = np.gradient(survey.mesh(path))
        growth = survey.canopy_at(path)
        if np.max(np.abs(rise)) > .2 or np.max(growth) > .84:
            continue
        a, b = pin([p-u*2.235, p+u*2.235])
        ground = survey.mesh(np.linspace(a, b, 13))
        if np.ptp(ground) > .25:
            continue
        score = distance + (1.-angle)*12 + np.std(rise)*12 + np.ptp(ground)*9
        yield score, edge, a, b, q


def anchor_posts(loop, edge, a, b):
    # The only interruption is a gate, from the last point back to the first.
    path = np.concatenate(([b], np.roll(loop, -edge-1, axis=0), [a]))
    poles = []
    for first, last in zip(path, path[1:]):
        distance = float(np.linalg.norm(last-first))
        n = max(1, round(distance/4.1), math.ceil(distance/6.))
        poles.extend(first+(last-first)*i/n for i in range(n))
    poles.append(path[-1])
    return pin(poles)


def fit_gate(survey, ring, poles):
    """Prefer a closed gate on a grazing enclosure. A gate can also be
    secured open, if its full sweep clears the elevated field surface."""
    a, b = poles[-1], poles[0]
    u = (b-a) / np.linalg.norm(b-a)
    v = left(u)
    sector = [a]
    for angle in np.linspace(0., math.pi*.5, 19):
        sector.append(a+(math.cos(angle)*u+math.sin(angle)*v)*4.34)
    if not Polygon(ring).buffer(.08).contains(Polygon(sector)):
        return False
    if not survey.valid(LineString(sector)):
        return False
    ground = survey.mesh(np.concatenate([np.linspace(a, d, 14) for d in sector]))
    threshold = np.max(survey.mesh(np.linspace(a, b, 13)))
    return bool(np.max(ground) < threshold+.115 and np.min(ground) > threshold-.42)


def paddocks(survey):
    polygons = []
    for label, (code, poly) in survey.map.items():
        if code != 25:
            continue
        for shape in survey.range_map(code, poly):
            if (shape.area < 2400 or shape.distance(survey.access[survey.source.nearest(shape)]) > 23
                    or min(shape.distance(Point(*b[:2])) for b in survey.barns) > 380):
                continue
            loop = clean_loop(survey, shape)
            if loop is None:
                print("No simple loop", label, round(shape.area))
                continue
            options = list(gate_candidates(survey, loop))
            # A fully open leaf is plausible only on fallow or vacant pasture
            # with a clear sweep and a short direct connection to a farm road.
            def order(r):
                feasible = fit_gate(survey, loop, anchor_posts(loop, *r[1:4]))
                return r[0] - (4.5 if feasible else 0.)
            options.sort(key=order)
            for _, edge, a, b, road in options:
                poles = anchor_posts(loop, edge, a, b)
                footprint = Polygon(poles)
                if (not footprint.is_valid or not survey.valid(footprint.exterior) or
                        survey.forbidden.intersects(footprint) or
                        any(footprint.distance(p) < 3 for p in polygons)):
                    continue
                polygons.append(footprint)
                opening = fit_gate(survey, loop, poles)
                yield label, poles, road, opening
                break
            else:
                print("No clear access", label, round(shape.area))


def silage_candidates(survey, barn, shore):
    x, y, angle, length, width, *_ = barn
    xs, ys = np.mgrid[-55:56:2, -55:56:2]
    p = pin(np.vstack([x+xs.ravel(), y+ys.ravel()]).T)
    select = sh.contains_xy(survey.select, p[:, 0], p[:, 1])
    p = p[select & sh.contains_xy(survey.arable, p[:, 0], p[:, 1])]
    if not len(p):
        return
    ip = (p-ORIGIN).astype(int)
    # A row of wrapped bales needs open, firm and drained ground. Avoid
    # mapped water and the shoreline. Only consider the edge of a usable
    # field and preserve a run for handling machinery.
    support = survey.grass[ip[:, 1], ip[:, 0]] > 175
    water = ndi.map_coordinates(shore, ((p-ORIGIN)/survey.step).T, order=1)
    p = p[support & (water > 58.) & (survey.mesh(p) > 2.5)]
    if not len(p):
        return
    pts = sh.points(p)
    nearest = survey.access[survey.source.nearest(pts)]
    approach = sh.distance(pts, nearest)
    road = sh.distance(pts, survey.roads[survey.network.nearest(pts)])
    stream = sh.distance(pts, survey.runoff[survey.river.nearest(pts)])
    major = sh.distance(pts, survey.heavy.geometries[survey.heavy.nearest(pts)])
    grade = np.hypot(survey.mesh(p+[3, 0])-survey.mesh(p-[3, 0]),
                     survey.mesh(p+[0, 3])-survey.mesh(p-[0, 3]))/6
    barn_gap = np.linalg.norm(p-[x, y], axis=-1)
    keep = ((grade < .095) & (stream > 62.) & (road > 6.) & (major > 17.)
            & (approach < 22.) & (barn_gap < 56.))
    # Prefer gradual, open verges near service outbuildings. A low
    # July NIR is supporting evidence for open grass, never a harvest date.
    indices = survey.observations.query(p)[1]
    near_ir = survey.cores[indices, 10] * 1.e-4
    score = 95*grade + .22*barn_gap + .26*approach + 5.*near_ir
    cols = min(7, max(4, round(length / 3.7)))
    rows = 2 if length*width >= 180 else 1
    half = .5 * (cols*1.34+.35)
    across = .5 * (rows*1.34+.35)
    for k in sorted(np.where(keep)[0], key=lambda j: score[j])[:75]:
        centre = p[k]
        route = np.array(sh.get_point(sh.shortest_line(pts[k], nearest[k]), 1).coords[0])
        v = (centre-route) / approach[k]
        if not survey.trunk_clear(np.linspace(centre, route, 65), 2.):
            continue
        if survey.obstacles.intersects(LineString([centre, route]).buffer(2.)):
            continue
        for direction in (math.atan2(-v[0], v[1]), angle, angle+math.pi*.5):
            phi = round((direction % math.pi) * (32768/math.pi)) * (math.pi/32768)
            u = np.array([math.cos(phi), math.sin(phi)])
            if abs(u @ v) > .55:
                continue
            base = rectangle(*centre, phi, 2*half, 2*across)
            if (not survey.arable.contains(base) or
                    survey.forbidden.intersects(base.buffer(1.8)) or
                    survey.buildings.distance(base) < 4. or
                    survey.road.distance(base) < 3.2):
                continue
            q = np.array([centre+du*u+dv*left(u)
                          for du in np.linspace(-half, half, 19)
                          for dv in np.linspace(-across, across, 7)])
            heights = survey.mesh(q)
            if np.ptp(heights) > .50:
                continue
            if (np.max(survey.canopy_at(q)) > .42 or
                    not survey.trunk_clear(q, 1.9)):
                continue
            delta = np.diff(heights.reshape(19, 7), axis=0)
            across_delta = np.diff(heights.reshape(19, 7), axis=1)
            maximum = max(np.max(np.abs(delta))*9/half,
                          np.max(np.abs(across_delta))*3/across)
            if maximum > .115:
                continue
            bare = survey.grass[(q[:, 1]-ORIGIN[1]).astype(int),
                                (q[:, 0]-ORIGIN[0]).astype(int)]/255.
            if np.mean(bare) < .84:
                continue
            loss = score[k] + np.ptp(heights)*8. + abs(u @ v)
            yield loss, centre, phi, cols, rows, route, base


def silage(survey, fields):
    shore = ndi.distance_transform_edt(survey.z > .2) * survey.step
    storage = []
    for barn in sorted(survey.barns, key=lambda b: -b[3]*b[4]):
        if barn[3]*barn[4] < 100:
            continue
        point = Point(*barn[:2])
        if any(point.distance(base) < 90. for base in storage):
            continue
        choices = list(silage_candidates(survey, barn, shore))
        for _, centre, phi, cols, rows, route, base in sorted(choices, key=lambda r: r[0]):
            if any(base.distance(field) < 7 for field in fields):
                continue
            if any(base.distance(other) < 110. for other in storage):
                continue
            storage.append(base)
            yield centre, phi, cols, rows, route, barn
            break


if __name__ == "__main__":
    survey = Survey()
    fields = []
    for label, poles, target, opening in paddocks(survey):
        z = survey.mesh(poles)
        field = Polygon(poles)
        fields.append(field)
        print(label, round(field.area), len(poles), "swing", opening, "road", np.round(target, 1),
              "gate", np.round(.5*(poles[0]+poles[-1]), 1), "slopes",
              np.round(np.percentile(abs(np.diff(z)/lengths(poles)), [50, 90, 100]), 2),
              np.round([np.min(lengths(poles)), np.max(lengths(poles))], 2))
    for centre, phi, cols, rows, route, barn in silage(survey, fields):
        print("Silage", centre, phi, cols, rows, np.round(route, 2), np.round(barn[:2], 2))
