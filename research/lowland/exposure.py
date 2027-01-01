"""Co-register surface-height residuals with summer 2022 surface reflectance."""

import hashlib

import numpy as np
import tifffile
from scipy import ndimage as ndi
from scipy.sparse import csr_matrix

# August 31 supplies the estimate. The other dates are for checking only.
scenes = ("S2A_32VLP_20220831_0_L2A", "S2B_32VLP_20220829_0_L2A", "S2A_32VLP_20220903_0_L2A")
bands = ("B04", "B03", "B02", "B08")
heights = {
    "west": "b57969198818495357607ed4b63c93c631cbaa0ee7ab257242134d2e40cdb106",
    "shore": "05853ffcbb9730093d8483da6d8309aa8784c0cccd1ad74f2181f99a18d30b47",
    "north": "cabc54555b85387b1494a95c2b56641bbcfd064ec2e5bff1f05c23f22793d465",
    "sandnes": "355b363f49431ec9a57b6d910a2dd4159de2b9b9441071090353bc90a40818cf",
}


def optical(work, window, scene):
    """Read only intersecting COG tiles. Values already include the BOA offset."""
    _, x, y, width, height, _ = window
    row = (6900000 - 6845000 - y - height) // 10
    col = (379200 + x - 300000) // 10
    shape = height // 10, width // 10
    j, i = np.indices(shape)
    i = i + col
    j = row + shape[0] - 1 - j
    result = np.empty((*shape, 4), "<u2")
    for band, channel in zip(bands, np.moveaxis(result, -1, 0), strict=True):
        for index in np.unique(11 * (j // 1024) + (i // 1024)):
            folder = "flight223" if index // 11 == 3 else "flight22"
            path = work / folder / f"{scene}-{band}.tif"
            with tifffile.TiffFile(path) as tif, path.open("rb") as src:
                im = tif.pages[0]
                georef = im.geotiff_tags
                if (
                    (im.tilelength, im.tilewidth) != (1024, 1024)
                    or im.shape != (10980, 10980)
                    or (
                        tuple(georef["ModelTiepoint"][3:5]) != (300000, 6900000)
                        or georef["ProjectedCSTypeGeoKey"] != 32632
                        or georef["ModelPixelScale"][:2] != [10.0, 10.0]
                    )
                ):
                    raise ValueError(f"Check revised source coordinates for {path.name}")
                src.seek(im.dataoffsets[index])
                block = src.read(im.databytecounts[index])
                data = im.decode(block, index)[0].reshape((1024, 1024))
                r, c = divmod(index, 11)
                inside = (j // 1024 == r) & (i // 1024 == c)
                channel[inside] = data[j[inside] % 1024, i[inside] % 1024]
    return result


def height(work, window):
    name, x, y, w, h, _ = window
    path = work / "flight22" / f"{name}-dom.tif"
    with tifffile.TiffFile(path) as tif:
        page = tif.pages[0]
        meta = page.geotiff_tags
        anchor = 379200 + x - 0.25, 6845000 + y + h - 0.25
        if (
            page.shape != (2 * h, 2 * w)
            or meta["ProjectedCSTypeGeoKey"] != 25832
            or not np.array_equal(anchor, meta["ModelTiepoint"][3:5])
            or meta["ModelPixelScale"][:2] != [0.5, 0.5]
        ):
            raise ValueError(f"Check registration of {name} surface")
        dom = page.asarray().astype("<f4")
    if hashlib.sha256(dom.tobytes()).hexdigest() != heights[name]:
        raise ValueError(f"Check revised {name} DOM")
    return dom[::-1]


def vigour(data):
    red, nir = data[..., 0], data[..., 3]
    return (nir - red) / np.maximum(0.001, nir + red)


def ramp(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def intercept(ground, canopy):
    # A ground return with residual height can come from the upstream
    # edge of a cell. Subtract the part predicted by grade and the
    # local scatter of measured ground, before estimating occupancy.
    smooth = ndi.gaussian_filter(ground, 1.3)
    slope = np.hypot(*np.gradient(smooth, 0.5))
    residual = np.abs(ground - smooth)
    excess = canopy - ground - 0.22 * slope - 1.6 * residual
    redress = ndi.gaussian_filter(ramp(excess, 0.06, 0.24), 1.6)
    high = ndi.gaussian_filter(ramp(excess, 0.44, 1.4), 1.9)
    # A hayfield can be green after mowing with no returns at all.
    # Only use structure to distribute vegetation within the footprint.
    cover = 1.0 - (1.0 - ramp(redress, 0.025, 0.44)) * (1.0 - ramp(high, 0.015, 0.25))
    return cover[1::2, 1::2], slope[1::2, 1::2]


def psf(n, offset=0.0, sigma=5.1):
    """Metre centres to 10 m observations, accounting for finite sampling support."""
    x = np.arange(n) + 0.5
    optics = np.exp(
        -0.5 * ((x[None, :] - x.reshape(-1, 10).mean(axis=1)[:, None] - offset) / sigma) ** 2
    )
    optics[optics < 0.0005] = 0.0
    return csr_matrix(optics / optics.sum(axis=1, keepdims=True))


def predict(x, w, y):
    return (x @ (y @ w).T).T


def register(cover, colour, domain):
    # Estimate only one translation per contiguous survey. Lidar sees
    # structures, the imager sees chlorophyll. Compare only among sites
    # within the nominal extraction margin where both kinds can occur.
    height, width = cover.shape
    support = ndi.maximum_filter(domain, size=6)

    def score(p):
        p = p - p.mean(axis=-1, keepdims=True)
        return p / np.maximum(np.linalg.norm(p, axis=-1, keepdims=True), 1.0e-6)

    shifts = np.arange(-6, 7)
    a = np.concatenate([psf(width, x).toarray() for x in shifts])
    b = np.concatenate([psf(height, y) @ cover for y in shifts])
    coarse = (
        (b @ a.T).reshape(len(shifts), height // 10, len(shifts), width // 10).transpose(0, 2, 1, 3)
    )
    r = score(coarse[..., support]) @ score(vigour(colour)[support])
    r -= 0.00016 * (shifts[:, None] ** 2 + shifts**2)
    y, x = np.unravel_index(r.argmax(), r.shape)
    return int(shifts[x]), int(shifts[y])


def foliage(rgbn):
    # Vegetation and mineral have comparable visible-red + NIR sums
    # here. Mix between the two endpoints in normalized difference.
    return np.clip((vigour(rgbn) - 0.105) / 0.68, 0.0, 1.0)


def refine(green, measured, slope, dx=0.0, dy=0.0, iterations=32):
    """Box-constrained land-cover fusion on a one-metre grid."""
    h, w = measured.shape
    x = psf(w, dx)
    y = psf(h, dy)
    xt, yt = x.T.tocsr(), y.T.tocsr()
    fine = predict(xt, green, yt) * 100.0

    # Preserve the orientation of transitions in measured cover and
    # grade. Flat ground should connect along a bench, not across a lip.
    def weight(axis):
        a = np.diff(measured, axis=axis)
        b = np.diff(slope, axis=axis)
        return 0.34 / (1.0 + 35.0 * a**2 + 12.0 * b**2)

    ex, ey = weight(1), weight(0)
    # The PSF is row stochastic. The largest column mass bounds the
    # squared operator norm. A four-neighbour graph contributes at most
    # eight times the largest conductance to the Lipschitz bound.
    mass = predict(xt, np.ones_like(green), yt) * 100.0
    fine /= np.maximum(mass, 0.001)
    prior = 0.80 * measured + 0.20 * fine
    state = prior.copy()
    last = state
    step = 1.0 / (mass.max() + 0.13 + 8.0 * 0.34)
    for k in range(iterations):
        residual = predict(x, state, y) - green
        gradient = 100.0 * predict(xt, residual, yt) + 0.13 * (state - prior)
        horizontal = ex * np.diff(state, axis=1)
        vertical = ey * np.diff(state, axis=0)
        gradient[:, 1:] += horizontal
        gradient[:, :-1] -= horizontal
        gradient[1:, :] += vertical
        gradient[:-1, :] -= vertical
        u = np.clip(state - step * gradient, 0.0, 1.0)
        state = u + (k / (k + 3.0)) * (u - last)
        last = u
    return last


spectra = {
    "west": "dc84ed86efe2b77329be2b0da0517796ba11ed6a7459d3dd0e67fdfd7ed3144f",
    "shore": "1a808ab1a419a69b7b2c1c37aa83c360ef8b9de4a3813c0fae7f1b89343eb4b7",
    "north": "14a6a0f56d8d4dce850192e22a5fda599cf0f2a1ae1656276b7652029210ef66",
    "sandnes": "4b2977e981534c9fa7496e883ccaed663a10487d3c10b45769fb7f090321f065",
}


def invert(work, window, domain, ground):
    name = window[0]
    dn = optical(work, window, scenes[0])
    if hashlib.sha256(dn.tobytes()).hexdigest() != spectra[name]:
        raise ValueError(f"Check revised {name} reflectance")
    rgbn = dn * 0.0001
    measured, grade = intercept(ground, height(work, window))
    x, y = register(measured, rgbn, domain)
    u = refine(foliage(rgbn), measured, grade, x, y)
    print(f"{name} reflectance offset {x:+d} m east, {y:+d} m north")
    return rgbn, u, (x, y)


def reduce_cell(a):
    # A 2.5 m square spans two one-metre cells and half of a third.
    # Split the middle sample between both children before filtering.
    def shrink(row):
        box = row.reshape(*row.shape[:-1], -1, 5)
        pair = np.empty((*box.shape[:-1], 2), dtype=a.dtype)
        middle = 0.2 * box[..., 2, None]
        # Populate the exact first and last pairs. The centre contributes to both.
        pair[..., 0] = box[..., 0] + box[..., 1]
        pair[..., 1] = box[..., 3] + box[..., 4]
        return (0.4 * pair + middle).reshape(*row.shape[:-1], -1)

    return shrink(shrink(a).T).T
