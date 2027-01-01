"""Reconstruct gravel, compacted surfaces and likely haul routes in N50 pits."""

from dataclasses import dataclass
import hashlib
import re
import subprocess
import zipfile

import numpy as np
import tifffile
from scipy import ndimage as ndi
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

from handling import loaders


# Local southwest sample centres, extents in metres, SHA-256 of decoded
# little-endian float32 terrain in the source top-down row order.
windows = [
    ('west', -4300, 13650, 400, 600,
     'cad21fa8ba6f45f5b23dc9a9a1651285abcd6985daccb80961d06548daaa3ba5'),
    ('shore', 6400, 5500, 300, 350,
     'e27b2d565bb7361fd4fb86371efdd91020349d69fb25fad83b24bc9dc2b98f83'),
    ('north', 5600, 11350, 450, 600,
     '9c8db93682fb90355dec0682b2a103057c77a882da9e35c4dde1dda8fcbf9ba7'),
    ('sandnes', 6100, 7550, 700, 700,
     'b8177c5c1d28a4aa9ef43ee1869dd857533eb784bcd8064be52ab3edcdc7c696')]
centre = np.array([379200, 6845000])  # ETRS89 / UTM zone 32N


def fetch(work):
    for layer, out, suffix in (("DTM", work / "quarries", ""), ("DOM", work / "flight22", "-dom")):
        out.mkdir(exist_ok=True)
        for name, x, y, width, height, _ in windows:
            path = out / (name + suffix + ".tif")
            if not path.is_file():
                request(path, layer, x, y, width, height)


def request(path, layer, x, y, width, height):
    left, low = centre + [x, y] - .25
    params = [f'bbox={left},{low},{left + width},{low + height}', 'bboxSR=25832',
              f'size={2 * width},{2 * height}', 'imageSR=25832',
              'renderingRule={"rasterFunction":"None"}',
              'interpolation=RSP_BilinearInterpolation', 'format=tiff',
              'pixelType=F32', 'compression=LZ77', 'f=image']
    url = f'https://hoydedata.no/arcgis/rest/services/{layer}/ImageServer/exportImage'
    args = ['curl', '-fsSL', '--retry', '2', '--max-time', '120', '-G', url]
    for param in params:
        args.extend(['--data-urlencode', param])
    tmp = path.with_suffix('.part')
    subprocess.run(args + ['-o', tmp], check=True)
    tmp.rename(path)


def terrain(work, window):
    name, x, y, width, height, digest = window
    with tifffile.TiffFile(work / 'quarries' / (name + '.tif')) as tif:
        page = tif.pages[0]
        meta = page.geotiff_tags
        anchor = centre + [x, y + height] - .25
        if (page.shape != (2 * height, 2 * width) or
                meta['ProjectedCSTypeGeoKey'] != 25832 or
                meta['ModelPixelScale'][:2] != [.5, .5] or
                not np.array_equal(anchor, meta['ModelTiepoint'][3:5])):
            raise ValueError(f'Check registration of {name} DTM')
        ground = page.asarray().astype('<f4')
    if hashlib.sha256(ground.tobytes()).hexdigest() != digest:
        raise ValueError(f'Check revised {name} DTM')
    return ground[::-1].astype(float)


def public_roads(archive):
    with zipfile.ZipFile(archive) as z:
        path, = (n for n in z.namelist() if n.endswith('_25832_N50Samferdsel_SOSI.sos'))
        data = z.read(path)
    for entry in re.split(rb'^\.[A-Z]+ \d+:', data, flags=re.M):
        if b'..OBJTYPE Veglenke' in entry and b'..TYPEVEG enkelBilveg' in entry:
            coords = re.findall(rb'^(\d+) (\d+)', entry, re.M)
            if len(coords) >= 2:
                yield np.asarray(coords, dtype=float)[:, ::-1] * .01 - centre


def road_distance(lo, hi, roads):
    # At metre centres. The mapped public road is only a potential entrance.
    mask = np.zeros(tuple((hi - lo)[::-1]), bool)
    for curve in roads:
        if np.any((curve.min(0) >= hi) | (curve.max(0) < lo)):
            continue
        for a, b in zip(curve[:-1], curve[1:]):
            xy = np.linspace(a, b, int(np.linalg.norm(b - a) * 2) + 2)
            index = np.rint(xy).astype(int)
            ok = np.all((index >= lo) & (index < hi), axis=1)
            x, y = (index[ok] - lo).T
            mask[y, x] = True
    if not mask.any():
        raise ValueError('No road near this site')
    return ndi.distance_transform_edt(~mask)


def ramp(z, a, b):
    t = np.clip((z - a) / (b - a), 0., 1.)
    return t * t * (3. - 2. * t)


def drive_graph(region, effort):
    # State is (metre centre, incoming heading). Traverse the sixteen
    # directions along a 5x5 ring. Limit the steering angle to one sector
    # per step so a low-cost reversal cannot masquerade as a vehicle route.
    headings = np.arange(16) * (np.pi / 8.)
    unit = np.column_stack([np.cos(headings), np.sin(headings)])
    moves = np.rint(unit * (2. / np.abs(unit).max(1, keepdims=True))).astype(int)
    points = np.transpose(np.where(region))
    ids = np.full(region.shape, -1, np.int32)
    ids[region] = np.arange(len(points))
    src, dst, weights = [], [], []
    for h, delta in enumerate(moves):
        end = points + delta
        ok = np.all((end >= 0) & (end < region.shape), axis=1)
        here, there = points[ok], end[ok]
        i, j = ids[tuple(here.T)], ids[tuple(there.T)]
        # Keep intermediate samples on the traversable bench.
        a, b = here + delta // 2, there - delta // 2
        ok = (j >= 0) & region[tuple(a.T)] & region[tuple(b.T)]
        cost = sum(effort[tuple(p[ok].T)] for p in (here, a, b, there))
        cost *= .25 * np.linalg.norm(delta)
        for turn in (-1, 0, 1):
            src.append(i[ok] * 16 + (h + turn) % 16)
            dst.append(j[ok] * 16 + h)
            weights.append(cost + abs(turn) * 1.65)
    size = len(points) * 16
    graph = csr_matrix((np.concatenate(weights), (np.concatenate(src), np.concatenate(dst))),
                       shape=(size, size))
    return graph, points


def paths(grade, rough, clearance, road):
    # Fit a truck through a bench. Connect graded work areas through broad
    # low-gradient corridors. Small isolated patches have no inferred routes.
    groups, _ = ndi.label(clearance >= 1.8, np.ones((3, 3)))
    effort = (1. + 1.8 * (grade / .18)**2 + 1.35 * (rough / .055)**2 +
              1.65 * (np.maximum(0., 3.8 - clearance) / 2.3)**2)
    penalty = 2.25 * effort + 1.75 * np.maximum(0., 4. - clearance)
    for index, count in enumerate(np.bincount(groups.ravel())):
        if not index or count < 380:
            continue
        region = groups == index
        graph, points = drive_graph(region, effort)
        origin = np.argmin((road + penalty)[region])
        starts = np.arange(16) + 16 * origin
        for branch in range(12):
            # Grow the access network toward useful, unserved work surfaces.
            cost, prior, _ = dijkstra(graph, indices=starts, return_predecessors=True,
                                      min_only=True)
            best = cost.reshape(-1, 16).min(axis=1)
            # A large cost alone may just be a tight loop in the
            # manoeuvring area. Reward actual unserved distance and
            # penalise excessive detours, rough and narrow destinations.
            service, _ = cKDTree(points[np.unique(starts // 16)]).query(points)
            reach = np.minimum(best, 2. * service)
            score = reach / np.sqrt(effort[region]) - .18 * best - penalty[region]
            score[~np.isfinite(score)] = -np.inf
            end = score.argmax()
            nodes = [end * 16 + cost[16*end:16*(end+1)].argmin()]
            while prior[nodes[-1]] >= 0:
                nodes.append(prior[nodes[-1]])
            ids = np.array(nodes[::-1]) // 16
            path = points[ids]
            length = np.r_[0., np.linalg.norm(np.diff(path, axis=0), axis=1).cumsum()]
            if length[-1] < (57 if branch else 25):
                break
            # Round truck turns, easing away from the original junction.
            t = np.linspace(0, length[-1], int(length[-1]) + 1)
            trace = np.column_stack([np.interp(t, length, p) for p in path.T])
            for sigma in (5., 3., 1.5):
                smooth = ndi.gaussian_filter1d(trace, sigma, axis=0, mode='nearest')
                smooth += (trace[0] - smooth[0]) * np.exp(-t[:, None] / sigma)
                iy, ix = np.rint(smooth).astype(int).T
                if (clearance[iy, ix] >= 1.).all():
                    starts = np.unique(np.r_[starts, (ids[:, None] * 16 + np.arange(16)).ravel()])
                    yield smooth
                    break
            else:
                break


@dataclass
class Worksite:
    lo: np.ndarray
    hi: np.ndarray
    routes: cKDTree | None
    confidence: np.ndarray | None
    pad: np.ndarray
    exposure: np.ndarray
    normal: np.ndarray
    rough: np.ndarray
    loaders: tuple | None


def morphology(dtm, lo, footprints, roads, veg):
    height, width = np.array(dtm.shape) // 2
    hi = lo + [width, height]
    xx, yy = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
    area = np.zeros((height, width), bool)
    for face in footprints:
        if np.any((face.min((0, 1)) >= hi) | (face.max((0, 1)) < lo)):
            continue
        for ((x, y), (a, b)) in face:
            if b != y:
                area ^= ((y > yy) != (b > yy)) & (xx < x + (yy - y) * (a - x) / (b - y))
    road = road_distance(lo, hi, roads)
    xy = np.stack([yy, xx], axis=0) * .10 + 2047.5
    i, j = np.floor(xy[:, 0, 0]).astype(int)
    a, b = np.ceil(xy[:, -1, -1]).astype(int) + 1
    veg = veg[i:a, j:b]
    xy -= np.array([i, j])[:, None, None]

    def layer(k):
        cells = ((veg >> k) & 15).astype('f') / 15.
        return ndi.map_coordinates(cells, xy, order=1, mode='nearest')

    # Smooth the DTM before differentiating it. Measure remaining vertical
    # scatter independently to reject benches obstructed by loose debris.
    z = ndi.gaussian_filter(dtm, 2.2)[::2, ::2]
    grade = np.hypot(*np.gradient(z))
    dz = dtm - ndi.gaussian_filter(dtm, 1.35)
    rough = np.sqrt(ndi.gaussian_filter(dz**2, 2.0))[::2, ::2]
    clear = (area & (grade < .19) & (rough < .065) & (layer(4) < .5) &
             (layer(12) < .26) & (road > 3.5))
    distance = ndi.distance_transform_edt(ndi.gaussian_filter(clear.astype('f'), .7) >= .47)
    tracks, trust = [], []
    for path in paths(grade, rough, distance, road):
        t = np.arange(len(path))
        targets = np.linspace(0, t[-1], 8 * t[-1] + 1)
        route = np.column_stack([np.interp(targets, t, p) for p in path.T])
        length = np.r_[0., np.linalg.norm(np.diff(route, axis=0), axis=1).cumsum()]
        # The end of a haul road fans out into a work pad.
        # Suppress the terminal segment and stretches with tight steering.
        tangent = np.gradient(path, axis=0)
        bend = np.linalg.norm(np.gradient(tangent, axis=0), axis=1)
        bend /= np.maximum(.25, np.sum(tangent**2, axis=1))
        terminal = ramp(length[-1] - length, 1., 18.) * ramp(length, -3., 6.)
        trust.append(terminal * (1. - .39 * ramp(np.interp(targets, t, bend), .076, .28)))
        tracks.append(route)
    centreline = cKDTree(np.concatenate(tracks)) if tracks else None
    confidence = np.concatenate(trust) if trust else None
    if tracks:
        # Fan out the wear at junctions. Mixing two different nearest
        # vectors there would otherwise create fictitious connected ruts.
        starts = cKDTree([path[0] for path in tracks])
        gap, _ = starts.query(centreline.data)
        confidence *= .53 + .47 * ramp(gap, 3.2, 9.5)
    # Lower half of B describes graded pads even when no path can be
    # inferred. The upper half is reserved for the route vector support.
    pad = (1. - ramp(rough, .017, .062)) * (1. - ramp(grade, .136, .30))
    pad = ndi.gaussian_filter(pad, .82)

    # Local relief and scatter describe sheltered fines below the cuts
    # and coarse stockpiles standing proud of a graded yard.
    lip = z - ndi.gaussian_filter(z, 5.)
    # Preserve shallow hollows in the work pads.
    hollow = ndi.gaussian_filter(dtm, 1.45)[::2, ::2] - ndi.gaussian_filter(z, 3.2)
    wear = .18 * np.tanh(14. * hollow) - .09 * np.tanh((rough - .021) * 67.)
    exposure = .54 + .34 * np.tanh(.97 * lip) - .16 * ramp(rough, .04, .20) + pad * wear
    print('DTM', lo, 'candidate routes', len(tracks), 'metres',
          round(sum(np.linalg.norm(np.diff(t, axis=0), axis=1).sum() for t in tracks)))
    # The 2.5 m surface fit smooths away sharp slope changes between
    # benches. Differentiate the original terrain before resampling.
    dy, dx = np.gradient(ndi.gaussian_filter(dtm, .80), .5)
    normal = -np.stack([dx, dy]) / np.sqrt(1. + dx**2 + dy**2)
    arms, traffic = loaders(tracks, distance, road, z, grade)
    # Loading tends to expose damp fines on smooth work pads. Keep
    # scuffed areas local and avoid altering loose rock faces.
    exposure -= pad * (.27 * traffic - .12 * ndi.gaussian_filter(traffic, 3.2))
    exposure = np.clip(exposure, 0., 1.)
    return Worksite(lo, hi, centreline, confidence, pad, ndi.gaussian_filter(exposure, .80),
                    normal, rough, arms)


def observations(mask, veg, spectral):
    y, x = np.where((mask != 0) & (veg != 0))
    data = spectral(x, y)
    nir, red = data[:, [3, 5, 7]], data[:, [0, 4, 6]]
    ndvi = (nir - red) / np.maximum(.001, nir + red)
    cover = (veg[y, x] >> 12) / 15.
    bare = .70 * ndvi[:, 0] + .30 * np.median(ndvi, axis=1)
    alpha = ((1. - ramp(bare, .23, .53)) * (1. - ramp(cover, .11, .38)) *
             ramp(nir[:, 0], .052, .118))
    # Preserve the measured brightness of bare mineral surfaces. A single
    # green band cannot distinguish a mixed margin from a bare aggregate.
    rgb = data[:, :3].clip(.02, .26)
    clean = (bare < .16) & (cover < .08) & (nir[:, 0] > .10)
    gravel = np.median(rgb[clean], axis=0)
    # Pull mixed or shadowed pixels toward the central material, then let
    # the runtime BRDF and terrain occlusion supply directional shading.
    trust = .80 - .40 * ramp(bare, .10, .45)
    pigment = gravel + trust[:, None] * (rgb - gravel)
    print('Quarry surveys', np.unique(mask[y, x]).size, 'cells', len(x),
          'equivalent m²', round(100 * alpha.sum()), 'mineral RGB', gravel)
    diffuse = np.column_stack([pigment / .28, np.ones_like(alpha)]) * alpha[:, None]
    return x, y, diffuse


def fragments(xx, yy, sites):
    coords = np.column_stack([xx.ravel(), yy.ravel()])
    for site in sites:
        ok = np.all((coords >= site.lo) & (coords < site.hi), axis=1)
        if ok.any():
            yield site, ok, (coords[ok] - site.lo)[:, ::-1]


def details(xx, yy, sites):
    extra = np.tile([.5, .5, 0., .5], (xx.size, 1))
    for site, ok, points in fragments(xx, yy, sites):
        extra[ok, 2] = .5 * ndi.map_coordinates(site.pad, points.T, order=1, mode='nearest')
        extra[ok, 3] = ndi.map_coordinates(site.exposure, points.T, order=1, mode='nearest')
        if site.routes is not None:
            # The perpendicular vector recovers sub-texel offsets through
            # bilinear filtering. Premultiply to avoid distant false trails.
            distance, nearest = site.routes.query(points)
            support = (1. - ramp(distance, 2.6, 6.6)) * site.confidence[nearest]
            delta = (points - site.routes.data[nearest])[:, ::-1]
            extra[ok, :2] += delta * (support[:, None] / 14.)
            pad_mix = ramp(support, .01, .40)
            extra[ok, 2] += pad_mix * (.5 * (1. + support) - extra[ok, 2])
    return extra.reshape(xx.shape + (4,))


def breaks(xx, yy, sites):
    extra = np.tile([.5, .5, .5, .5], (xx.size, 1))
    for site, ok, points in fragments(xx, yy, sites):
        for k, channel in enumerate(site.normal):
            n = ndi.map_coordinates(channel, 2. * points.T, order=1, mode='nearest')
            extra[ok, k] = (128. + 127. * n) / 255.
        scatter = ndi.map_coordinates(site.rough, points.T, order=1, mode='nearest')
        extra[ok, 3] = .5 * (1. - ramp(scatter, .014, .093))
        if site.loaders is not None:
            routes, axes, weights = site.loaders
            distance, nearest = routes.query(points)
            support = (1. - ramp(distance, 1.55, 3.8)) * weights[nearest]
            lateral = np.sum((points - routes.data[nearest]) * axes[nearest], axis=1)
            extra[ok, 2] += lateral * (support / 8.)
            load = ramp(support, .01, .32)
            extra[ok, 3] += load * (.5 * (1. + support) - extra[ok, 3])
    return extra.reshape(xx.shape + (4,))


def insert(atlas, mask, veg, spectral, footprints, work):
    # The 256-row directory has an unused 864-column strip to the right.
    # B indexes a 10 m reflectance page and a 4x4 work surface directory.
    x, y, diffuse = observations(mask, veg, spectral)
    roads = list(public_roads(work / 'Stryn.zip'))
    faces = [np.asarray(lines) / 100. - centre for _, lines in footprints]
    sites = []
    for window in windows:
        ground = terrain(work, window)
        sites.append(morphology(ground, np.array(window[1:3]), faces, roads, veg))
    ids = set()
    for dx in [-2, 2]:
        for dy in [-2, 2]:
            ids.update(zip(((y + dy) // 16).tolist(), ((x + dx) // 16).tolist()))
    if len(ids) > 36:
        raise ValueError('Quarry surface chart capacity exceeded')
    table = np.full((4100, 4100), -1, np.int32)
    table[y + 2, x + 2] = np.arange(len(x))
    diffuse = np.vstack([diffuse, np.zeros(4)])
    # Only the base level of the 10 m colour page can contribute at the
    # distances where the two finer surveys are used. Include the
    # complete bilinear halo around positive coverage.
    active = diffuse[:-1, 3] > 0.
    centres = cKDTree(np.column_stack([x[active], y[active]]) * 10. - 20475.)
    tiles = set()
    for dx in [-1, 1]:
        for dy in [-1, 1]:
            tiles.update(zip((y[active] + dy) // 4, (x[active] + dx) // 4))
    if len(tiles) > 19 * 9:
        raise ValueError('Quarry detail capacity exceeded')
    print('Quarry pages', len(ids), 'detail pairs', len(tiles))
    parents = {key: k for k, key in enumerate(sorted(ids))}
    for (j, i), k in parents.items():
        atlas[j, i, 2] = (k + 1) / 255.
        u = 256 + k * 20
        page = table[j * 16:j * 16 + 20, i * 16:i * 16 + 20]
        # Leave one empty texel at the coarsest mip for bilinear
        # samples at the lidar survey boundary above the directory.
        atlas[8:28, u:u+20] = diffuse[page]

    # Pack the two 40 m charts side by side. Working surfaces have two
    # texels of overlap for trilinear filtering through level 1. Normals
    # use one texel of overlap and fade out before minification.
    for k, (j, i) in enumerate(sorted(tiles)):
        parent = parents[j // 4, i // 4]
        atlas[28 + j % 4, 256 + 4 * parent + i % 4, 0] = (k + 1) / 255.
        row, col = divmod(k, 19)
        top, left = 40 + row * 24, 256 + col * 44
        for n, inset, start, build in ((16, 2, left, details), (22, 1, left + 20, breaks)):
            size = n + 2 * inset
            coord = np.arange(size) + .5 - inset
            xx, yy = np.meshgrid(*[(coord + n * t) * (40. / n) - 20480. for t in (i, j)])
            chart = build(xx, yy, sites)
            # Omit unreachable data beyond the 10 m colour filter plus
            # 6.25 m of mip support or one measured-normal texel.
            distance, _ = centres.query(np.stack([xx, yy], axis=-1), p=np.inf)
            chart[distance > (16.3 if inset == 2 else 12.)] = 0.
            atlas[top:top+size, start:start+size] = chart
