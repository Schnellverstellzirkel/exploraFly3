"""Cook the outer KERV elevation survey and fractional land cover from local USGS tiles."""

import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
from urllib.parse import urlencode

import numpy as np
from scipy import ndimage
import tifffile

from kerdata import across, along, start


def sources():
    imagery = "https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer"
    elevation = "https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer"
    for j in range(3):
        for i in range(3):
            x, y = 481984 + 6144 * i, 3306984 + 6144 * j
            yield f"tile-{i}-{j}.tif", imagery, (x, y, x + 6144, y + 6144), 1024, 6
    yield "basin.tif", elevation, (446000, 3268000, 542000, 3364000), 1200, 80


def urls():
    for name, service, box, n, pitch in sources():
        query = dict(f="image", format="tiff", bbox=",".join(map(str, box)), bboxSR=26914,
                     imageSR=26914, size=f"{n},{n}", pixelType="U8" if pitch == 6 else "F32")
        if pitch == 6:
            query.update(bandIds="0,1,2,3", renderingRule='{"rasterFunction":"None"}')
        query.update(interpolation="RSP_BilinearInterpolation", compression="LZ77")
        print(name, service + "/exportImage?" + urlencode(query))


def read(folder):
    raster = np.empty((3072, 3072, 4), dtype=np.uint8)
    fingerprint = sha256()
    for name, _, box, n, pitch in sources():
        with tifffile.TiffFile(folder / name) as tile:
            tags = tile.pages[0].geotiff_tags
            img = tile.asarray()
        if (tags["ProjectedCSTypeGeoKey"] != 26914 or
                not np.allclose(tags["ModelPixelScale"][:2], pitch) or
                not np.allclose(tags["ModelTiepoint"][-3:-1], (box[0], box[3]), rtol=0, atol=.01)):
            raise ValueError(f"{name} has a different coordinate system")
        fingerprint.update(img.tobytes())
        if pitch == 6:
            if img.shape != (n, n, 4) or img.dtype != np.uint8:
                raise ValueError(f"Expected four byte bands in {name}")
            x, y = (box[0] - 481984) // pitch, (box[1] - 3306984) // pitch
            raster[y:y+n, x:x+n] = img[::-1]
        else:
            if img.shape != (n, n) or not np.isfinite(img).all():
                raise ValueError(f"Expected elevations in {name}")
            dem = img
    print("Source pixels", fingerprint.hexdigest())
    return dem, raster


def hills(dem):
    # 160 m cells. Convert UTM east and north into the common local runway frame.
    y, x = np.mgrid[:384, :384]
    xy = start + (x * 160 - 30640)[..., None] * across + (y * 160 - 26400)[..., None] * along
    positions = (xy - [446000, 3364000]) / [80, -80] - .5
    smooth = ndimage.gaussian_filter(dem, .82)
    height = ndimage.map_coordinates(smooth, positions[..., ::-1].transpose(2, 0, 1),
                                     order=1, cval=np.nan)
    z = height.astype(float) - 479.52496
    if not np.all((z >= -192) & (z <= 320)):
        raise ValueError("Elevation outside the airfield datum")
    # Half-metre resolution in the same 16-bit range as the 40 m survey.
    print(f"Elevation range {z.min():.2f} to {z.max():.2f} m")
    return np.minimum(65535, np.rint((z + 192) * 2) * 64).astype("<u2")


def ramp(lo, hi, x):
    t = np.clip((x - lo) / (hi - lo), 0., 1.)
    return t * t * (3. - 2. * t)


def seam(ground):
    # The 40 m pack already covers the airport in higher detail. Its
    # union of valid sample centres can be inferred from the repeated
    # boundary heights. Verify this against the pack before replacing
    # the extrapolated corners. See pack_ground.fill_nans.
    y, x = np.mgrid[:1024, :1024]
    xy = start + (x*40 - 20460)[..., None]*across + (y*40 - 5980)[..., None]*along
    east, north = np.moveaxis(xy, -1, 0)
    wide = (east >= 481020) & (east <= 521940) & (north >= 3283020) & (north <= 3323940)
    middle = (east >= 483005) & (east <= 503475) & (north >= 3306005) & (north <= 3326475)
    occupied = wide | middle
    raw = subprocess.check_output(["zstd", "-qdc", str(ground)])
    if not raw.startswith(b"EFKERR02"):
        raise ValueError("Check the original airfield grid")
    samples = np.frombuffer(raw, "<u2", offset=96+2*1856*1856, count=1024**2)
    height = samples.reshape(1024, 1024).cumsum(axis=0, dtype=np.uint16)
    gap, nearest = ndimage.distance_transform_edt(~occupied, return_indices=True)
    prior = height[tuple(nearest)].astype(float)
    smooth = ndimage.gaussian_filter(prior, 22., mode="nearest")
    residual = np.abs(prior + (smooth-prior)*ramp(0, 28, gap) - height)
    if residual.max() > 1 or (~occupied).sum() != 175222:
        raise ValueError("Source coverage disagrees with the original elevation pack")
    print(f"Extrapolated {(~occupied).sum()} cells, worst error {residual.max():.4f} codes")
    # Include the 480 m transition exclusively outside the finer data.
    support = np.zeros((1536, 1536), bool)
    support[512:, 256:1280] = occupied
    weight = ramp(0, 12, ndimage.distance_transform_edt(~support))
    return np.rint(255*weight).astype(np.uint8)


def fractional_cover(img):
    # Brightness separates dense woody cover from herbaceous growth.
    # NIR contrast against red and green disambiguates pale fields,
    # pavement, shadowed crowns and open water.
    r, g, b, nir = np.moveaxis(img.astype(np.float32), -1, 0)
    y = .213*r + .715*g + .072*b
    vi = (nir-r) / (nir+r+1)
    wi = (g-nir) / (g+nir+1)
    water = ramp(.05, .24, wi) * (1.-ramp(96, 133, g)) * ramp(-2, 9, g-r)
    wood = (1.-water) * ramp(-.068, .162, vi+.0033*(119-y)) * (1.-ramp(126, 159, y))
    open_land = 1.-water-wood
    stone = open_land * np.maximum(ramp(162, 211, y)*(1.-ramp(-.02, .16, vi)), ramp(.071, .23, -vi))
    live = (open_land-stone) * ramp(-.074, .146, vi)
    return np.stack((wood, stone, water, live), axis=-1)


def cover(raster):
    # Resolve the middle square at 6 m. In each dimension, integrate
    # adjacent pairs of cells beyond 3072 m from the atlas centre.
    cells = np.empty((2048, 2048, 4), np.uint8)
    for begin, scale, dest in ((0, 2, 0), (1024, 1, 512), (2048, 2, 1536)):
        rows = 64 // scale
        for offset in range(0, 1024, 64):
            y = begin + offset
            bands = np.split(fractional_cover(raster[y:y+64]), 3, axis=1)
            for i in (0, 2):
                bands[i] = bands[i].reshape(64, 512, 2, 4).mean(axis=2)
            cells_y = np.concatenate(bands, axis=1)
            areas = cells_y.reshape(rows, scale, 2048, 4).mean(axis=1)
            # Round cumulative area so all fractions plus the remaining
            # dry pasture sum to one, including cells with open water.
            edges = np.rint(5*np.cumsum(areas, axis=-1)) * 51
            k = dest + offset // scale
            cells[k:k+rows] = np.diff(edges, axis=-1, prepend=0)
    if np.max(cells.sum(axis=2)) > 255:
        raise ValueError("Invalid area fractions")
    print("Mean area fractions", cells.mean(axis=(0, 1))/255.)
    return cells


def pack(folder, path, ground):
    dem, raster = read(folder)
    heights = hills(dem)
    weights = seam(ground)
    fractions = cover(raster)
    raw = b"EFVALE01" + heights.tobytes() + weights.tobytes()
    raw += fractions.transpose(2, 0, 1).tobytes()
    print("Uncompressed valley", len(raw), sha256(raw).hexdigest())
    subprocess.run(["zstd", "-q", "-14", "--check", "-o", str(path)], input=raw, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--urls", action="store_true", help="print source names and export URLs")
    parser.add_argument("folder", type=Path, nargs="?")
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--ground", type=Path, default=Path("assets/kerrville.ground.zst"))
    args = parser.parse_args()
    if args.urls:
        urls()
    elif args.folder and args.output:
        pack(args.folder, args.output, args.ground)
    else:
        parser.error("Provide the tile folder and output path or --urls")
