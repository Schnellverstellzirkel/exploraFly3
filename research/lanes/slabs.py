#!/usr/bin/env python3
"""Match short spans to road ends and fit the decks to surface returns.

See BRIDGES.md for data credits. Run from the repository root after v02/paint.py.
"""
from collections import Counter
import hashlib
import json
import math
import re
import subprocess
import sys

import numpy as np
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree
import tifffile

from bridges import BASE, CENTRE

DATUM = 34.05

# SHA256 of each decoded north-first raster in little-endian float32.
HASH = {
    '383408_6845317_DOM.tif': 'ac72697579eb6f1cb2bb27e12b20627d18ff0e22b32a4fc30eafa2cefbcdd6b6',
    '383408_6845317_DTM.tif': '4341896dfe789cb03649672a60bac290731803008d73a14558cd11385c60c8ae',
    '384376_6838772_DOM.tif': '26c51b5da7a8587e3f12c11e94c50e11d69d7e2f5918564fb0efc59b0e7c7e74',
    '384376_6838772_DTM.tif': 'a7f45604f81ecb7bf974d720a35e062bdf57dc6d2fd0a92c9aa958b6be502c3f',
    '384396_6838767_DOM.tif': '0ad15582415b2c30f3049aaab3e3b35fd5714e88d4d516b2499ad295de863aa3',
    '384396_6838767_DTM.tif': 'dd849f76d132968ba350b23ba52a101d9018754a8916a8c6ec55e64469b73736',
    '385699_6850560_DOM.tif': 'ed4e68a29778f0c57db47fe6d586d7af8feb643b372338c08283bf0b7d357fb0',
    '385699_6850560_DTM.tif': '6162b9e5f86f57c4fabde95a558fd767fa40c24c4cc9c4d4fcf5dd3dc6268ad2',
    '391406_6858420_DOM.tif': '01550f7d4fcf45704ade89925f6618604d1e64d6b054a65ccb519100bc7d9a18',
    '391406_6858420_DTM.tif': '267a0ba9285095e5cf917a9d97e61e96a8c69cb525bdedab65de6bc4cac71822',
}


def heights(site, kind, samples):
    x, y = np.floor(site + CENTRE).astype(int) - 28
    path = BASE / f'{x}_{y}_{kind}.tif'
    if not path.exists():
        args = ['curl', '-fsSL', '--retry', '2', '--max-time', '60', '-G',
                f'https://hoydedata.no/arcgis/rest/services/{kind}/ImageServer/exportImage']
        for p in (f'bbox={x-.25},{y-.25},{x+55.75},{y+55.75}', 'bboxSR=25832',
                  'imageSR=25832', 'size=112,112', 'renderingRule={"rasterFunction":"None"}',
                  'interpolation=RSP_BilinearInterpolation', 'format=tiff', 'pixelType=F32',
                  'compression=LZ77', 'f=image'):
            args.extend(['--data-urlencode', p])
        subprocess.run(args + ['-o', str(path)], check=True)
    with tifffile.TiffFile(path) as tif:
        page = tif.pages[0]
        meta = page.geotiff_tags
        if not (meta['ProjectedCSTypeGeoKey'] == 25832 and
                meta['ModelPixelScale'][:2] == [.5, .5] and
                meta['ModelTiepoint'][3:5] == [x-.25, y+55.75]):
            raise ValueError(f'Unexpected registration for {path}')
        data = page.asarray().astype('<f4')
    digest = hashlib.sha256(data.tobytes()).hexdigest()
    if HASH.get(path.name) != digest:
        raise ValueError(f'Check new survey edition {path} SHA256 {digest}')
    points = 2 * (samples + CENTRE - [x, y])
    return map_coordinates(data[::-1].astype(float), np.moveaxis(points[..., ::-1], -1, 0),
                           order=1, cval=np.nan) - DATUM


def approaches(links, centre, axis, half, spacing):
    """Match the two stations used by Span::section on each bank."""
    across = [-axis[1], axis[0]]
    delta = links[:, 2:4] - links[:, :2]
    near = ((np.abs(delta @ axis) > .8 * np.linalg.norm(delta, axis=1)) &
            (np.linalg.norm(links[:, :2] - centre, axis=1) < 100.))
    delta, roads = delta[near], links[near]
    stations, phases = [], []
    for side in (-1, 1):
        for reach in (spacing, spacing * 2.):
            start = roads[:, :2] - centre - side * (half + reach) * axis
            t = -(start @ axis) / (delta @ axis)
            offset = (start + delta * t[:, None]) @ across
            valid, = np.where((t >= 0.) & (t <= 1.) & (abs(offset) < 5.))
            if not len(valid):
                return None
            i = valid[np.argmin(abs(offset[valid]))]
            stations.append((offset[i], roads[i, 4]))
            if reach == spacing:
                # The marked lane survey uses a 6 m period with 3 m on.
                # Express its phase at the abutment, moving outwards.
                phase = roads[i, 6] + t[i] * np.linalg.norm(delta[i])
                if np.dot(delta[i], axis) * side < 0:
                    phase = 3. - phase
                phases.append((phase - reach) % 6. if roads[i, 5] == 2 else -1.)
    return stations, phases


def grade_fit(site, path, side, width, t):
    """Check independent cross sections along the road surface."""
    samples = path[:, None, :] + np.linspace(-.26, .26, 7)[:, None] * side * width
    surface = np.median(heights(site, 'DOM', samples), axis=1)
    bare = np.median(heights(site, 'DTM', samples), axis=1)
    grade, height = np.polyfit(t, surface, 1)
    rms = np.sqrt(np.mean((surface - height - grade * t)**2))
    if rms >= .1:
        # A vehicle or other obstacle can obscure the centre of a deck.
        # Estimate a lower profile, then refit only if a majority of the
        # wider strip supports that surface within 11 cm.
        samples = path[:, None, :] + np.linspace(-.37, .37, 15)[:, None] * side * width
        z = heights(site, 'DOM', samples)
        along = np.broadcast_to(t[:, None], z.shape)
        grade, height = np.polyfit(t, np.quantile(z, .2, axis=1), 1)
        support = np.abs(z - height - grade * along) < .11
        if support.mean() < .55:
            return None
        grade, height = np.polyfit(along[support], z[support], 1)
        rms = np.sqrt(np.mean((z[support] - height - grade * along[support])**2))
        print(f"Lower profile supported by {support.sum()}/{z.size} samples", file=sys.stderr)
    return grade, height, rms, height - bare[len(t) // 2]


def joint(a, side, rows):
    """Two nearby abutments can share a short straight road link."""
    end = a['centre'] + side * (.5 * a['length']) * a['axis']
    for b in rows:
        if b is a:
            continue
        for sign in (-1, 1):
            other = b['centre'] + sign * (.5 * b['length']) * b['axis']
            reach = np.linalg.norm(other - end)
            if not (10. <= reach < 20.):
                continue
            axis = (other - end) / reach
            if (np.dot(axis, side * a['axis']) < .997 or
                    np.dot(axis, -sign * b['axis']) < .997):
                continue
            width = a['stations'][2 * int(side > 0)][1]
            if abs(b['stations'][2 * int(sign > 0)][1] - width) > .05:
                continue
            # One cross section in world coordinates shared by both meshes.
            across = np.array([-axis[1], axis[0]])
            mid = (end + other) * .5
            sample = mid + np.linspace(-.26, .26, 7)[:, None] * across * width
            height = np.median(heights(a['site'], 'DOM', sample))
            low, high = a['height'] + side * a['grade'], b['height'] + sign * b['grade']
            if abs(height - .5 * (low + high)) > .2:
                continue
            lateral = np.array([-a['axis'][1], a['axis'][0]])
            yaw = math.atan2(np.dot(axis * side, lateral), np.dot(axis * side, a['axis']))
            return (side * np.dot(mid - end, a['axis']), np.dot(mid - end, lateral),
                    height, width, yaw)
    return None


def generate():
    data = json.loads((BASE / 'bridges.json').read_text())
    if data['metadata']['returnert'] >= data['metadata']['sidestørrelse']:
        raise ValueError('Bridge API response is paginated, refresh all pages first.')
    roads, previous, phase = [], None, 0.
    for row in (BASE / 'v02/olden-bridge.tsv').read_text().splitlines():
        x, y, u, v, w, kind, style = row.split()
        if previous != (x, y, kind):
            phase = 0.
        previous = (u, v, kind)
        if kind in ('highway', 'paved'):
            roads.append(list(map(float, (x, y, u, v, w, style, phase))))
            phase = (phase + math.hypot(float(u) - float(x), float(v) - float(y))) % 6.
    nodes = Counter(tuple(p) for road in roads for p in (road[:2], road[2:4]))
    ends = cKDTree([p for p, count in nodes.items() if count == 1])
    links = np.asarray(roads)
    rows = []

    for obj in sorted(data['objekter'], key=lambda obj: obj['id']):
        props = {p['id']: p['verdi'] for p in obj['egenskaper']}
        if props.get(1263) != 'Vegbru' or props.get(11317, '').strip() != 'Trafikkert':
            continue
        kind = props.get(9182, '')
        steel = kind.startswith('Stålbjelkebru') and props.get(1404) == 'Stål'
        if not (steel or (kind.startswith('Platebru') and props.get(1404) == 'Betong')):
            continue
        geom = obj['geometri']
        if geom['srid'] != 5972 or not geom['wkt'].startswith('LINESTRING Z'):
            continue
        length, span, width = (props.get(i, 0) for i in (1313, 1971, 13015))
        if not (4. <= length <= (20. if steel else 12.) and
                .7 * length <= span <= length and width > 3.):
            continue
        line = re.search(r'\((.+)\)', geom['wkt'])[1].split(',')
        points = np.array([s.split() for s in line], float)
        if points[:, 2].min() <= DATUM + .15:
            continue
        raw = points[[0, -1], :2] - CENTRE
        distance, indices = ends.query(raw)
        if max(distance) > 5. or indices[0] == indices[1]:
            continue
        a, b = ends.data[indices]
        gap = np.linalg.norm(b - a)
        if abs(length - gap) > 1.5 or np.dot(b - a, raw[1] - raw[0]) < .8 * gap * length:
            continue
        centre, axis = (a + b) * .5, (b - a) / gap
        for spacing in (10., 5.):
            profile = approaches(links, centre, axis, length * .5, spacing)
            if profile:
                break
        if not profile:
            print(f"VT60 {obj['id']} incomplete approaches", file=sys.stderr)
            continue

        # A median across the central strip avoids parapet returns. The
        # channel is visible only in the bare-earth model under the deck.
        t = np.linspace(-1., 1., 17)
        path = centre + t[:, None] * axis * (.5 * length)
        side = np.array([-axis[1], axis[0]])
        site = raw.mean(0)
        fit = grade_fit(site, path, side, width, t)
        if fit is None:
            continue
        grade, height, rms, clearance = fit
        print(f"VT60 {obj['id']} gap {gap:.2f} m, centre {height:.3f} m, "
              f"RMS {rms:.3f} m, channel {clearance:.2f} m", file=sys.stderr)
        if not (height > .15 and rms < .10 and abs(grade) < .05 * length and clearance > .5):
            continue
        stations, phases = profile
        rows.append(dict(centre=centre, axis=axis, length=length, site=site, grade=grade,
                         height=height, stations=stations, phases=phases, spacing=spacing,
                         span=span, width=width, steel=steel, id=obj['id']))

    for row in rows:
        x, y = row['centre']
        axis = row['axis']
        phases = row['phases']
        pairs = ', '.join(f'{{{d:.4f}, {w:.2f}}}' for d, w in row['stations'])
        joints = [joint(row, sign, rows) for sign in (-1, 1)]
        extension = ''
        if any(joints):
            parts = ['{' + ', '.join(f'{v:.7f}' for v in q) + '}' if q else '{}' for q in joints]
            extension = f", {row['spacing']:.1f}, {{{', '.join(parts)}}}"
        elif row['spacing'] < 10:
            # Close neighbours require either a complete connector or
            # unambiguous approaches on both sides.
            continue
        print(f"    // NVDB VT60 {row['id']}")
        print(f"    {{{{{x:.4f}, {y:.4f}, {row['height']:.4f}}}, "
              f"{{{axis[0]:.8f}, {axis[1]:.8f}, 0}}, {row['grade']:.4f}, 0.,")
        print(f"     {row['length']:.3f}, {row['span']:.3f}, {row['width']:.3f}, "
              f"{str(row['steel']).lower()}, {{{pairs}}},")
        print(f'     {{{phases[0]:.4f}, {phases[1]:.4f}}}{extension}}},')


if __name__ == '__main__':
    print('// Generated by research/lanes/slabs.py. Data credit in research/lanes/BRIDGES.md.')
    generate()
