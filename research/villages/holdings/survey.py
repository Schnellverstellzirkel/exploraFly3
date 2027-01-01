#!/usr/bin/env python3
"""Measure dominant gables in registered terrain windows. See README.md."""

import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import zipfile

import numpy as np
import tifffile

from fetch import cache, here, requests, towns


def registrations():
    """Only keep position and broad use for occupied building families."""
    rows = []
    for town in towns:
        with zipfile.ZipFile(cache / f'{town}_2026.zip') as archive:
            raw = archive.read(f'Basisdata_{town}_25832_MatrikkelenBygning_SOSI.sos')
        head, *entries = raw.split(b'\n.PUNKT ')
        tags = ('...KOORDSYS 22', '...ORIGO-NØ 0 0', '...ENHET 0.01', '..TEGNSETT UTF-8')
        if any(tag.encode() not in head.splitlines() for tag in tags):
            raise ValueError(f'Check CRS and units for {town}')
        for entry in entries:
            if b'..OBJTYPE Bygning' not in entry:
                continue
            status = re.search(rb'^\.\.BYGGSTAT (\S+)', entry, re.M)[1]
            if status not in (b'TB', b'FA', b'MB'):
                continue
            kind = int(re.search(rb'^\.\.BYGGTYP_NBR (\d+)', entry, re.M)[1])
            # Avoid representing churches, towers, hotels and office blocks
            # with the small timber and metal structures of the game.
            if not (111 <= kind <= 183 or kind in (231, 239, 241, 245, 249, 522, 523, 524, 529)):
                continue
            (ny, ex), = re.findall(rb'^(\d+) (\d+)', entry, re.M)
            rows.append((int(ex), int(ny), kind))
    return sorted(set(rows), key=lambda p: (p[1], p[0], p[2]))


def samples(bounds, layer):
    w, s, e, n = bounds
    path = cache / f'{w}_{s}_{layer}.tif'
    with tifffile.TiffFile(path) as tif:
        page = tif.pages[0]
        tags = page.geotiff_tags
        if (page.shape != (n - s, e - w) or tags['ProjectedCSTypeGeoKey'] != 25832 or
                tags['ModelPixelScale'][:2] != [1., 1.] or tags['ModelTiepoint'][3:5] != [w, n]):
            raise ValueError(f'Check registration of {path}')
        z = page.asarray().astype('<f4')
    return z[::-1].tobytes(), hashlib.sha256(z.tobytes()).hexdigest()


def fit(bounds, solver, fold, capture):
    points = registrations()
    xy = np.array([p[:2] for p in points]) / 100.
    # Require up to 32 m for solver traces. Assign a point once, even
    # where survey windows overlap.
    selected = set()
    hashes = []
    results = []
    for box, expected in requests(bounds):
        w, s, e, n = box
        ok = np.all((xy >= [w+32, s+32]) & (xy < [e-32, n-32]), axis=1)
        picks = [i for i in np.flatnonzero(ok) if i not in selected]
        selected.update(picks)
        grids, digests = zip(*(samples(box, layer) for layer in ('DTM', 'DOM')))
        if list(digests) != expected and not capture:
            raise ValueError(f'Check revised elevations in window {box}')
        hashes.append(' '.join(map(str, (*box, *digests))))
        data = bytearray(struct.pack('<iii', e-w, n-s, len(picks)))
        data.extend(grids[0])
        data.extend(grids[1])
        for i in picks:
            x, y, kind = points[i]
            data.extend(struct.pack('<ffi', x/100.-w, y/100.-s, kind))
        report = subprocess.check_output([solver, str(fold)], input=data)
        pairs = zip(picks, report.decode('ascii').splitlines(), strict=True)
        for i, line in pairs:
            results.append(' '.join(map(str, (*points[i], w, s, line))))
    if capture:
        (cache / 'windows.txt').write_text('\n'.join(hashes) + '\n')
    path = cache / ('fits.tsv' if fold < 0 else f'held{fold}.tsv')
    path.write_text('\n'.join(results) + '\n')
    fit = np.loadtxt(path)
    measured = fit[fit[:, 5] > 0]
    print('Occupied points', len(points), 'window tests', len(fit), 'fits', len(measured))
    interior, close, held, accurate, errors = measured[:, -5:].sum(axis=0)
    print('Interior support', int(close), 'of', int(interior))
    if held:
        print('Held support', int(accurate), 'of', int(held), 'MAE', errors / held)


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('--solver', type=Path, default=Path('build/holdings-fit'))
    args.add_argument('--fold', type=int, default=-1, choices=range(-1, 5))
    args.add_argument('--capture', type=Path, help='New bounds. Record hashes in the cache.')
    opt = args.parse_args()
    fit(opt.capture or here / 'windows.txt', opt.solver, opt.fold, opt.capture is not None)
