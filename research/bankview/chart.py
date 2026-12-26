"""Estimate a search area using numeric samples from the attached cockpit map.

No network calls, image exports or changes to the source file. Run from the
project root after fetch.py --only coarse-map. Coordinates below are in km.
"""
from pathlib import Path
from time import perf_counter
import numpy as np
from PIL import Image
from scipy import fft, ndimage, optimize
import tifffile


# Manually observed corners in the original 719 x 1280 JPEG.
CORNERS = np.array([(229, 801), (359, 821), (326, 1054), (191, 1036)])


def plane(corners=CORNERS):
    """Project a nominal 3:5 display rectangle into the original image."""
    a, b = [], []
    for (u, v), (x, y) in zip([(0, 0), (480, 0), (480, 800), (0, 800)], corners):
        a.extend([[u, v, 1, 0, 0, 0, -u*x, -v*x], [0, 0, 0, u, v, 1, -u*y, -v*y]])
        b.extend([x, y])
    return np.r_[np.linalg.solve(a, b), 1].reshape(3, 3)


def samples():
    source, = Path(".codex-attachments").glob("*/*/1000154368.jpg")
    with Image.open(source) as image:
        if image.size != (719, 1280) or image.mode != "RGB":
            raise ValueError("This measurement uses the native 719 by 1280 RGB attachment")
        rows, cols = np.mgrid[795:1060, 185:365].reshape(2, -1)
        r, g, b = np.asarray(image)[rows, cols].astype(float).T
    xy = np.vstack((cols + .5, rows + .5, np.ones(len(rows))))
    x, y, h = np.linalg.solve(plane(), xy)
    x, y = x / h, y / h

    # Foreground UI, corner dial and route overlays are poor terrain samples.
    mask = (y > 100) & (y < 665) & (x > 16) & (x < 464) & ~((x < 170) & (y > 515))
    blue = (b > g + 15) & (x < 280) & (y < 355)
    mask &= (g > 25) & (g < 150) & (blue | (b < g + 5))
    # Infer a rough rank of elevation from the green-to-brown palette.
    value = ((r - g) / np.maximum(45, g) + .5).clip(.05, .7)
    value[blue] = -.08
    return np.column_stack(((x - 240) / 480, (y - 400) / 480, value, r - g, g, b - g))[mask]


def proposals(dtm, observations):
    # 800 m cells for the coarse position sweep. Constrain the display centre
    # to the high country. The projection footprint stays inside the map.
    field = dtm.reshape(256, 4, 256, 4).mean(axis=(1, 3))
    n = len(field)
    ii, jj = np.indices(field.shape)
    x, y, value = observations[:, :3].T
    outer = np.hypot(x, y).max()
    gauss = ndimage.gaussian_filter
    for width in np.geomspace(10, 84, 21):
        diameter = width / .8
        sigma, broad = max(.6, diameter / 50), diameter / 7
        band = gauss(field, sigma) - gauss(field, broad)
        band /= np.sqrt(gauss(band**2, diameter * .4) + 1e4)
        spectrum = fft.rfft2(band)
        radius = int(outer * diameter + 2)
        side = 2 * radius + 1
        valid = ((ii > radius) & (jj > radius) & (ii < n - radius) &
                 (jj < n - radius) & (field > 750))
        index = np.arange(-radius, radius + 1)
        for angle in range(0, 360, 6):
            c, s = np.cos(np.radians(angle)), np.sin(np.radians(angle))
            col = np.rint(diameter * (c*x - s*y)).astype(int)
            row = np.rint(diameter * (s*x + c*y)).astype(int)
            bins = (row + radius) * side + col + radius
            # Weighted local averages on the survey lattice, including an
            # explicit support estimate for missing data in the map.
            w = np.bincount(bins, minlength=side**2).reshape(side, side).astype(float)
            z = np.bincount(bins, value, minlength=side**2).reshape(side, side)
            w, z = gauss(w, sigma), gauss(z, sigma)
            diff = z / np.maximum(.01, w) - gauss(z, broad) / np.maximum(.01, gauss(w, broad))
            w = np.minimum(1, 2 * w / w.max())
            kernel = np.zeros_like(field)
            kernel[np.ix_(index, index)] = w * diff / np.sqrt(np.sum(w * diff**2) * w.sum())
            score = fft.irfft2(spectrum * fft.rfft2(kernel).conj())
            score[~valid] = -np.inf
            i, j = np.unravel_index(score.argmax(), score.shape)
            yield score[i, j], 280 + (j + .5) * .8, 6964.8 - (i + .5) * .8, angle, width


def transform(east, north, angle, width):
    c = width * np.cos(np.radians(angle))
    s = width * np.sin(np.radians(angle))
    return np.array([east, north, c, -s, s, c, 0., 0.])


def terrain(dtm, sigma):
    h = ndimage.gaussian_filter(dtm, sigma).astype(float)
    slope_s, slope_e = np.gradient(h, 200)
    return h * .001, slope_e, slope_s


def project(p, x, y):
    east, north, a, b, c, d, g, h = p
    denom = 1 + g*x + h*y
    return east + (a*x + b*y) / denom, north - (c*x + d*y) / denom


def design(features, points):
    x, y, _, r, g, b = points.T
    channels = np.column_stack((r, g, b))
    data = channels - channels.mean(axis=0)
    scale = data.std(axis=0)

    def loss(p, report=False):
        east, north = project(p, x, y)
        ij = [(6964.8 - north) / .2 - .5, (east - 280) / .2 - .5]
        h, de, ds = [ndimage.map_coordinates(f, ij, order=1) for f in features]
        # Fit map palette and hill shade by linear variable projection.
        w = np.column_stack((h, h*h, de, ds, de*de + ds*ds, np.ones(len(h))))
        coeff = np.linalg.lstsq(w, data, rcond=None)[0]
        pred = w @ coeff
        residual = (data - pred) / scale
        if report:
            land = h > .5
            print("Land elevation vs red-green %.4f, fitted vs green %.4f" %
                  (np.corrcoef(h[land], data[land, 0])[0, 1],
                   np.corrcoef(pred[land, 1], data[land, 1])[0, 1]))
        return np.mean(np.sqrt(1 + residual**2) - 1)
    return loss


def search(dtm, points):
    start = perf_counter()
    candidates = sorted(proposals(dtm, points), reverse=True)
    print("Proposals %d, FFT sweep %.2f s" % (len(candidates), perf_counter() - start))
    print("Largest coarse response", np.round(candidates[0], 4))
    # Inspect the top proposal for every (rotation, scale) with a different
    # criterion. Small footprints often produce spurious high FFT responses.
    loss = design(terrain(dtm, 3.), points[::12])
    ranked = sorted((loss(transform(*q[1:])), i) for i, q in enumerate(candidates))
    for value, i in ranked[:5]:
        print("Palette loss %.5f, FFT rank %d" % (value, i + 1),
              np.round(candidates[i], 4))
    q = transform(*candidates[ranked[0][1]][1:])
    for sigma in (3., 2., 1.):
        fit = design(terrain(dtm, sigma), points[::5])
        result = optimize.minimize(fit, q, method="BFGS", options={"eps": 1e-4, "maxiter": 60})
        q = result.x
        print("Level %g, loss %.6f" % (sigma, result.fun), np.round(q, 4))
    full = design(terrain(dtm, 1.), points)
    full(q, report=True)
    print("Display centre E%.1f N%.1f, width %.2f km, grid angle %.2f degrees" %
          (1000*q[0], 1000*q[1], np.hypot(q[2], q[4]), np.degrees(np.arctan2(q[4], q[2]))))
    print("Total %.2f s" % (perf_counter() - start))
    return q


if __name__ == "__main__":
    raw = tifffile.imread(".cache/bankview/dtm.tif")
    heights = np.where((raw > 0) & (raw <= 2700), raw, 0)
    search(heights, samples())
