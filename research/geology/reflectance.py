"""Summarise the spectral distribution on high, exposed ground.

The game does not use this analysis as an image. Small blue-band byte
ranges support a check of the relative colour of the green and red bands.
Contains modified Copernicus Sentinel data (2018).
"""

from pathlib import Path
import runpy
import sys
import numpy as np
from scipy import ndimage
import tifffile


base = Path(__file__).resolve().parents[2]
cache = base / ".cache/geology"
asset = "S2A_32VLP_20180726_1_L2A"


def fetch():
    partial = runpy.run_path(str(base / "tools/sentinel"))["partial"]
    for row in (2, 5):
        path = cache / "blue" / str(row)
        path.mkdir(exist_ok=True, parents=True)
        partial.__globals__["folder"] = path
        partial(asset, "B02", (8, row, 9, row+1))


def band(row, name):
    pitch = 20 if name == "B11" else 10
    folder = cache / "blue" / str(row) if name == "B02" else base / ".cache/sentinel"
    with tifffile.TiffFile(folder / f"{asset}-{name}.tif") as f:
        p = f.pages[0]
        assert f.geotiff_metadata["ModelTiepoint"][3:5] == [300000., 6900000.]
        assert f.geotiff_metadata["ModelPixelScale"][:2] == [pitch, pitch]
        assert p.tilewidth == 1024 and p.tilelength == 1024
        idx = 4+6*(row//2) if pitch == 20 else 8+11*row
        f.filehandle.seek(p.dataoffsets[idx])
        payload = f.filehandle.read(p.databytecounts[idx])
        arr = p.decode(payload, idx)[0].reshape((1024, 1024)).astype("f")
    if pitch == 10:
        return arr
    y, x = np.indices(arr.shape, dtype="f")*.5-.25
    return ndimage.map_coordinates(arr, (y+512*(row % 2), x), order=1, mode="nearest")


def measure(name, e, n, row):
    field = np.memmap(cache / (name+"-h.f32"), np.float32, "r", shape=(4096, 4096))
    b, g, r, nir, swir = [band(row, f"B{i:02d}") for i in [2, 3, 4, 8, 11]]
    north = 6900000 - row*10240
    west = 300000 + 8*10240
    x = (west-e)//10+2048
    y = (north-n)//10+2048
    assert min(x, y-1024) >= 0 and max(x+1024, y) < 4096
    f = field[y-1024:y+1, x:x+1025][::-1]
    a, c, d, z = f[:-1, :-1], f[:-1, 1:], f[1:, :-1], f[1:, 1:]
    h = (a+c+d+z)*.25
    dx = (c+z-a-d)*.05
    dy = (a+c-d-z)*.05
    nz = 1/np.sqrt(1+dx*dx+dy*dy)
    inc = np.maximum(0., (.736-.114*dx+.667*dy)*nz)
    correction = (.736*nz+.4)/(inc+.4)
    ndvi = (nir-r)/np.maximum(1, nir+r)
    ndsi = (g-swir)/np.maximum(1, g+swir)
    rgb = np.stack((r, g, b), axis=-1)*correction[:, :, None]*.0001
    # Prefer measurements under similar sky exposure, remove cold snow, lake
    # edges and vegetated lowlands. No photo pixel is involved.
    use = ((h > 850) & (inc > .4) & (nz > .4) & (ndsi < .1) &
           (nir > 600) & (swir > 600) & (ndvi > -.1))
    # A comparison for close-to-normal illumination at the original solar
    # elevation. The canopy projection cosine here is removed for bare rock.
    flat = (1.136 / (.736*nz+.4))[:, :, None]
    print(name, "NDVI", "n", "R/G/B median", "p10/90 green", "flat R/G/B")
    for lo, hi in [(-.1, .2), (.2, .4), (.4, .55), (.55, .7), (.7, .82), (.82, 1.)]:
        selected = use & (ndvi >= lo) & (ndvi < hi)
        data = rgb[selected]
        if len(data) < 100:
            continue
        rows = [*np.median(data, axis=0), *np.percentile(data[:, 1], [10, 90]),
                *np.median(data*flat[selected], axis=0)]
        print(f"{lo:5.2f} {hi:5.2f} {len(data):8}", " ".join(f"{v:.4f}" for v in rows))


if __name__ == "__main__":
    if "--fetch" in sys.argv:
        fetch()
    else:
        measure("fjord", 397000, 6879200, 2)
        measure("olden", 379200, 6845000, 5)
