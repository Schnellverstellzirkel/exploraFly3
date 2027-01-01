#!/usr/bin/env python3
"""Public Kartverket data, see README.md. Requests run one at a time."""

import hashlib
from pathlib import Path
import subprocess
import sys

cache = Path('.cache/zoning')
here = Path(__file__).resolve().parent
towns = ('4651_Stryn', '1525_Stranda')
snapshots = {
    '4651_Stryn.zip': 'e53ba93d56d170b7629ea239342acbd719116072c35a0bc4a1de48d72a21b928',
    '1525_Stranda.zip': '879740d6c2f9ea0bf5a7e82027a8d907d7d7818f78404de07a4e6550f150bbc2',
    '4651_Stryn_2026.zip': 'ef0e562264f8c041891d87baaa74e1aa2833cbdffc8060705276a02d4021a7e6',
    '1525_Stranda_2026.zip': '91fd34eb19b9629a05e777ad08379c52ce437cb0aff94ca11791d6e8530c00cd',
}


def download(path, url, params=()):
    if path.exists():
        return
    args = ['curl', '--compressed', '-fsSL', '--retry', '2', '--max-time', '120',
            '--max-filesize', '30000000', '-H', 'X-Client: ExploraFly3/scenery', '-G', url]
    for param in params:
        args += ['--data-urlencode', param]
    part = path.with_suffix('.part')
    subprocess.run(args + ['-o', part], check=True)
    part.replace(path)


def archives():
    for town in towns:
        for dataset, tail in [('N50Kartdata', ''), ('MatrikkelenBygning2026', '_2026')]:
            path = cache / f'{town}{tail}.zip'
            source = f'https://nedlasting.geonorge.no/geonorge/Basisdata/{dataset}/SOSI'
            download(path, f'{source}/Basisdata_{town}_25832_{dataset}_SOSI.zip')
            if hashlib.sha256(path.read_bytes()).hexdigest() != snapshots[path.name]:
                raise ValueError(f'Check revised {path}')


def requests(bounds):
    for line in bounds.read_text().splitlines():
        if line.startswith('#') or not line.strip():
            continue
        w, s, e, n, *digests = line.split()
        yield (int(w), int(s), int(e), int(n)), digests


def heights(bounds):
    for (w, s, e, n), _ in requests(bounds):
        if not (0 < e - w <= 2048 and 0 < n - s <= 2048):
            raise ValueError('Unexpected elevation window')
        for layer in ('DTM', 'DOM'):
            path = cache / f'{w}_{s}_{layer}.tif'
            params = [f'bbox={w},{s},{e},{n}', 'bboxSR=25832', f'size={e-w},{n-s}',
                      'imageSR=25832', 'renderingRule={"rasterFunction":"None"}',
                      'interpolation=RSP_BilinearInterpolation', 'format=tiff',
                      'pixelType=F32', 'compression=LZ77', 'f=image']
            url = f'https://hoydedata.no/arcgis/rest/services/{layer}/ImageServer/exportImage'
            download(path, url, params)
            print(path, path.stat().st_size, flush=True)


if __name__ == '__main__':
    cache.mkdir(parents=True, exist_ok=True)
    archives()
    heights(Path(sys.argv[1]) if len(sys.argv) > 1 else here / 'windows.txt')
