"""Pack NIBIO SR16R dominant tree classes. Run from the repository root."""
import hashlib
from pathlib import Path
import subprocess
import zlib

import numpy as np
import tifffile


# Uncompressed ZIP members sr16_{county}_SRRTRESLAG.tif in the 2026-08-31
# EPSG:25832 county archives. Fetch 19 MB in place of the two full archives.
SOURCE = 'https://kart8.nibio.no/uttak_Download/sr16raster/'
MEMBERS = [
    (46, 2192836972, 12496940, '20d1af6277048479c087fad9eb163b26ca42e802a5be1a0464373803a333c0cf'),
    (15, 1072479274, 6243056, 'c7474818b72a081c543327939829e9cde55ea06a9404462c3a2a98a4567a31ee'),
]
SIDE = 2564


def fetch(county, start, size, digest):
    path = Path('.cache/sr16') / f'sr16_{county}_SRRTRESLAG.tif'
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        data = path.read_bytes()
    else:
        data = subprocess.check_output([
            'curl', '-fsSL', '--retry', '2', '--max-filesize', str(size),
            '--range', f'{start}-{start + size - 1}', f'{SOURCE}{county}_25832_sr16_RASTER.zip'])
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f'SR16R edition changed for {path.name}')
    if not path.exists():
        path.write_bytes(data)
    return path


def tile(counties, x, y):
    # Centre on the *preceding* 16 m grid line. Fjord eastings and Olden
    # northings need a half-cell offset at lookup time. Keep a two-cell apron.
    west, north = x // 16 - SIDE // 2, y // 16 + SIDE // 2
    cells = np.zeros((SIDE, SIDE), np.uint8)
    for path in counties:
        with tifffile.TiffFile(path) as tif, path.open('rb') as stream:
            page = tif.pages[0]
            east, top = page.tags['ModelTiepointTag'].value[3:5]
            assert page.tags['ModelPixelScaleTag'].value[:2] == (16, 16)
            assert page.compression == 8 and page.rowsperstrip == 1 and page.predictor == 1
            assert not east % 16 and not top % 16
            u, v = west - int(east) // 16, int(top) // 16 - north
            assert 0 <= u <= page.imagewidth - SIDE
            for i in range(max(0, v), min(v + SIDE, page.imagelength)):
                stream.seek(page.dataoffsets[i])
                raw = zlib.decompress(stream.read(page.databytecounts[i]))
                row = np.frombuffer(raw, '<i2')[u:u + SIDE]
                valid = row != -9999
                values = row[valid]
                if np.any((values < 1) | (values > 3)):
                    raise ValueError('Unknown SR16R species code')
                cells[i - v, valid] = values
    print(x, y, 'none, spruce, pine, broadleaf', np.bincount(cells.ravel()))
    # South to north. Four consecutive 2-bit cells in increasing bit order.
    return np.bitwise_or.reduce(cells[::-1].reshape(-1, 4) << np.array([0, 2, 4, 6], 'u1'),
                                axis=1).tobytes()


if __name__ == '__main__':
    files = [fetch(*entry) for entry in MEMBERS]
    raw = tile(files, 397000, 6879200) + tile(files, 379200, 6845000)
    subprocess.run(['zstd', '-q', '-17', '--check', '-f', '-o', 'assets/species.zst'],
                   input=raw, check=True)
