"""Reconstruct gravel, compacted surfaces and likely haul routes in N50 pits."""

import hashlib
import re
import subprocess
import zipfile
from dataclasses import dataclass

import exposure as regolith
import numpy as np
import tifffile
from handling import loaders
from scipy import ndimage as ndi
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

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
    fraction: np.ndarray
    coarse: np.ndarray
    extent: np.ndarray
    pigment: np.ndarray
    ground: np.ndarray


def ground_type(region, dtm, work, window):
    height, width = region.shape
    # Anchor the optical sensor to the independent surface returns.
    # An N50 face authorizes extraction, but does not imply bare ground.
    zone = domain(region)
    image, leaves, (dx, dy) = regolith.invert(work, window, zone >= 0.5, dtm)
    # Integrate coverage BEFORE paging. The two survey resolutions then
    # represent exactly the same area, down to UNORM quantization.
    fraction = regolith.reduce_cell(region * (1.0 - leaves))
    quarter = fraction.reshape(height // 10, 4, width // 10, 4)
    coarse = quarter.mean(axis=(1, 3))
    # Colour is sampled at the new local registration, not at a pixel
    # displaced into the neighbouring trees. Local mixtures have less
    # influence than the centre of a fully exposed bench.
    y, x = np.indices(coarse.shape)
    rgb = np.stack(
        [
            ndi.map_coordinates(
                image[..., k], (y - dy * 0.1, x - dx * 0.1), mode="nearest", order=1
            )
            for k in range(3)
        ],
        axis=2,
    )
    # A returned quarry face need not be bare. Give partially recovered
    # ground its own endmember. Clip disturbance to the footprint and
    # restrict it to the neighbourhood of working gravel.
    nearby = ndi.gaussian_filter(coarse, 1.0, mode="constant")
    scar = coarse + (zone - coarse) * ramp(nearby, 0.012, 0.27)
    return leaves, fraction, coarse, scar, rgb


def survey_mask(window, footprints):
    _, west, south, width, height, _ = window
    lo = np.array([west, south])
    hi = lo + [width, height]
    xx, yy = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
    area = np.zeros((height, width), bool)
    for face in footprints:
        if np.any((face.min((0, 1)) >= hi) | (face.max((0, 1)) < lo)):
            continue
        shell = np.zeros_like(area)
        for (x, y), (a, b) in face:
            if b != y:
                shell ^= ((y > yy) != (b > yy)) & (xx < x + (yy - y) * (a - x) / (b - y))
        area |= shell
    return area


def local_faces(footprints):
    return [np.asarray(lines) / 100.0 - centre for _, lines in footprints]


def domain(region):
    height, width = region.shape
    return region.reshape(height // 10, 10, width // 10, 10).mean(axis=(1, 3))


def morphology(dtm, window, footprints, roads, work):
    lo = np.array(window[1:3])
    height, width = np.array(dtm.shape) // 2
    hi = lo + [width, height]
    area = survey_mask(window, footprints)
    road = road_distance(lo, hi, roads)
    leaves, fraction, coarse, scar, pigment = ground_type(area, dtm, work, window)

    # Smooth the DTM before differentiating it. Measure remaining vertical
    # scatter independently to reject benches obstructed by loose debris.
    z = ndi.gaussian_filter(dtm, 2.2)[::2, ::2]
    grade = np.hypot(*np.gradient(z))
    dz = dtm - ndi.gaussian_filter(dtm, 1.35)
    rough = np.sqrt(ndi.gaussian_filter(dz**2, 2.0))[::2, ::2]
    clear = area & (grade < 0.19) & (rough < 0.065) & (leaves < 0.36) & (road > 3.5)
    distance = ndi.distance_transform_edt(ndi.gaussian_filter(clear.astype("f"), 0.7) >= 0.47)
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
    normal = -np.stack([dx, dy]) / np.sqrt(1.0 + dx**2 + dy**2)
    arms, traffic = loaders(tracks, distance, road, z, grade)
    # Loading tends to expose damp fines on smooth work pads. Keep
    # scuffed areas local and avoid altering loose rock faces.
    exposure -= pad * (0.27 * traffic - 0.12 * ndi.gaussian_filter(traffic, 3.2))
    exposure = np.clip(exposure, 0.0, 1.0)
    return Worksite(
        lo,
        hi,
        centreline,
        confidence,
        pad,
        ndi.gaussian_filter(exposure, 0.80),
        normal,
        rough,
        arms,
        fraction,
        coarse,
        scar,
        pigment,
        z,
    )


def observations(sites):
    location, colour, strengths, grades = [], [], [], []
    zones = []
    for site in sites:
        j, i = np.nonzero(site.extent > 0.0)
        zones.append(site.extent[j, i])
        points = np.column_stack([i, j]) + ((site.lo + 20480) // 10)
        location.append(points)
        strengths.append(site.coarse[j, i])
        colour.append(site.pigment[j, i])
        dy, dx = np.gradient(ndi.gaussian_filter(site.ground, 4.0))
        grades.append(np.hypot(dx, dy)[j * 10 + 5, i * 10 + 5])
    x, y = np.concatenate(location).T
    rgb = np.concatenate(colour).clip(0.02, 0.26)
    alpha = np.concatenate(strengths)
    grade = np.concatenate(grades)
    scar = np.concatenate(zones)
    clean = (alpha > 0.90) & (grade < 0.2)
    gravel = np.median(rgb[clean], axis=0)
    # Coarse reflectance includes light and shadow from the acquisition.
    # Prefer the level bench endmember on strongly inclined sites.
    trust = 0.83 * ramp(alpha, 0.35, 0.92) * (1.0 - 0.78 * ramp(grade, 0.10, 0.55))
    pigment = gravel + trust[:, None] * (rgb - gravel)
    print(
        "Quarry surveys",
        len(x),
        "cells, equivalent m²",
        round(100 * alpha.sum()),
        "mineral RGB",
        gravel,
    )
    # The exposed samples fall close to a line in visible reflectance.
    # Retain exact luminance and red/blue contrast. Project the middle
    # band residual along the neutral axis, before premultiplication.
    red, green, blue = pigment.T
    mid = 0.5 * (red + blue)
    delta = green - mid - 0.008
    r = red + 0.715 * delta
    b = blue + 0.715 * delta
    packed = np.stack([r * scar / 0.28, b * scar / 0.28, alpha, scar], axis=1)
    assert np.all((packed >= 0.0) & (packed <= 1.0))
    assert np.all(packed[:, :3] <= packed[:, 3:] + 1.0e-6)
    print("Mineral reconstruction RMS", np.sqrt(np.mean(delta**2, axis=0)))
    return x, y, packed


def coverage(sites):
    # The alpha channel of the 256² page directory is independent of
    # the three lookup channels. Use 18² texels per tile, including a
    # shared halo beyond each 40 m square. No atlas growth.
    tiles = {}
    for site in sites:
        x0, y0 = (site.lo + 20480) * 2 // 5
        a = site.fraction
        yy, xx = np.where(a > 0.5 / 255.0)
        yy += y0
        xx += x0
        occupied = set()
        for i in (-1, 1):
            for j in (-1, 1):
                occupied.update(zip((yy + j) // 16, (xx + i) // 16))
        source = np.pad(a, 18)
        for j, i in sorted(occupied):
            x = i * 16 - x0 + 17
            y = j * 16 - y0 + 17
            assert (j, i) not in tiles
            tiles[j, i] = source[y : y + 18, x : x + 18]
    return tiles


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


def insert(atlas, footprints, work):
    roads = list(public_roads(work / "Stryn.zip"))
    faces = local_faces(footprints)
    sites = [morphology(terrain(work, w), w, faces, roads, work) for w in windows]
    x, y, diffuse = observations(sites)
    tiles = coverage(sites)
    ids = set()
    for dx in [-2, 2]:
        for dy in [-2, 2]:
            ids.update(zip(((y + dy) // 16).tolist(), ((x + dx) // 16).tolist()))
    if len(ids) > 36 or len(tiles) > 180:
        raise ValueError(
            f"Check extraction atlas capacity for {len(ids)} plots, {len(tiles)} tiles"
        )
    table = np.full((4100, 4100), -1, np.int32)
    table[y + 2, x + 2] = np.arange(len(x))
    diffuse = np.vstack([diffuse, np.zeros(4)])
    print("Quarry pages", len(ids), "detail triples", len(tiles))
    parents = {key: k for k, key in enumerate(sorted(ids))}
    for (j, i), k in parents.items():
        atlas[j, i, 2] = (k + 1) / 255.0
        u = 256 + k * 20
        page = table[j * 16 : j * 16 + 20, i * 16 : i * 16 + 20]
        # An empty row at the coarsest mip protects the lidar edge.
        atlas[8:28, u : u + 20] = diffuse[page]

    # Pack the two rectangular grids separately below the subdirectory.
    # Only the working surface uses the next mip. Each rectangle and
    # overlap are aligned to that level.
    for k, (j, i) in enumerate(sorted(tiles)):
        parent = parents[j // 4, i // 4]
        atlas[28 + j % 4, 256 + 4 * parent + i % 4, 0] = (k + 1) / 255.0
        row, col = divmod(k, 14)
        atlas[8 + 18 * row : 26 + 18 * row, 18 * col : 18 + 18 * col, 3] = tiles[j, i]
        for n, inset, cols, base, build in ((16, 2, 43, 32, details), (22, 1, 36, 132, breaks)):
            row, col = divmod(k, cols)
            size = n + 2 * inset
            top, left = base + size * row, 256 + size * col
            coord = np.arange(size) + 0.5 - inset
            xx, yy = np.meshgrid(*[(coord + n * t) * (40.0 / n) - 20480.0 for t in (i, j)])
            chart = build(xx, yy, sites)
            atlas[top : top + size, left : left + size] = chart
