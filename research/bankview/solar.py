"""Constrain summer illumination numerically from the glider photograph and real terrain.

No game colour frame, exposure values or rendered shading are inputs.
"""
import ctypes
from time import perf_counter
import numpy as np
from scipy import ndimage

from align import axes
from horizon import CACHE
from seasonal import SCENES
from snow import Samples, photo


def trace(east, north, azimuth):
    # The sample origin is the centre of the first 10 m terrain vertex.
    raw = np.memmap(CACHE / "taf.r16", mode="r", dtype="<u2", shape=(4096, 4096))
    field = raw.astype("f")/16 - 125.5
    x, y = (east - 399960)*.1, (north - 6874520)*.1
    z = ndimage.map_coordinates(field, [y, x], order=1, output=float)
    eyes = np.column_stack((x, y, z + .08))
    bearing = np.radians(azimuth)
    directions = np.column_stack((np.sin(bearing), np.cos(bearing)))
    shade = np.empty((len(x), len(azimuth)), float)
    matrix = np.ctypeslib.ndpointer(np.float64, 2, flags="C_CONTIGUOUS")
    raster = np.ctypeslib.ndpointer(np.float32, 2, flags="C_CONTIGUOUS")
    lib = ctypes.CDLL("./build-bankview/ridge.so")
    fn = lib.bank_shade
    fn.restype = None
    fn.argtypes = [raster, ctypes.c_int, ctypes.c_double, matrix, ctypes.c_int, matrix,
                   ctypes.c_int, matrix, ctypes.c_double, ctypes.c_double, ctypes.c_double]
    # The entire terrain is below 2010 m. The 18 degree lower limit bounds
    # traversal. Include adjacent occluders from 4 m onward.
    start = perf_counter()
    fn(field, len(field), 10., eyes, len(x), directions, len(azimuth), shade,
       4., 2010., np.tan(np.radians(18)))
    print("Traced %d bearings in %.3f s" % (shade.size, perf_counter() - start))

    # One-cell Gaussian scale reduces sensitivity to small pose and DTM errors.
    a = ndimage.gaussian_filter(field, 1.)

    def h(u, v):
        return ndimage.map_coordinates(a, [y + v, x + u], order=1, output=float)

    normal = np.column_stack((h(-1, 0) - h(1, 0), h(0, -1) - h(0, 1), np.full(len(x), 20.)))
    normal /= np.linalg.norm(normal, axis=1)[:, None]
    return shade, normal


def candidates(azimuth):
    # Approximate N62.115 and true north bearing +1.25 degrees in UTM 32.
    # Restrict declination to the summer half-year. Include the original
    # nominal 220/47 separately so it can be evaluated on the same receivers.
    a, e = np.meshgrid(azimuth, np.arange(18., 52.1, 2.))
    phi = np.radians(62.115)
    decl = np.degrees(np.arcsin(np.sin(phi)*np.sin(np.radians(e)) +
                      np.cos(phi)*np.cos(np.radians(e))*np.cos(np.radians(a - 1.25))))
    valid = (decl < 23.45) & (decl >= 10)
    points = np.column_stack((a[valid], e[valid]))
    points = np.vstack((points, (220., 47.)))
    direction, elevation = np.radians(points).T
    vectors = np.array([np.sin(direction)*np.cos(elevation),
                        np.cos(direction)*np.cos(elevation), np.sin(elevation)])
    return points, vectors, np.searchsorted(azimuth, points[:, 0]), np.tan(elevation)


def partial_correlations(direct, observation, control, rows):
    # Project both the predictor and the observations off the same nuisance
    # subspace. This prevents July albedo, green growth and distance gradients
    # being counted directly as evidence for one sun direction.
    q = np.linalg.qr(control[rows])[0]

    def project(values):
        v = values[rows]
        r = v - q @ (q.T @ v)
        return r / np.maximum(np.linalg.norm(r, axis=0), 1e-8)

    return project(observation).T @ project(direct)


def run():
    s = Samples()
    idx = np.flatnonzero((s.y % 4 == 1) & (s.x % 4 == 1) & (s.h > 1120))
    x, y, distance = s.x[idx], s.y[idx], s.d[idx]
    azimuth = np.arange(60., 305., 4.)
    shade, normal = trace(s.east[idx], s.north[idx], azimuth)
    poses, vectors, column, limit = candidates(azimuth)
    exposed = np.maximum(0., normal @ vectors)
    beam = np.where(shade[:, column] > limit, 0, exposed)
    # Use the same packed ground predictors as the cover generator. The
    # additional L2A albedo estimate uses its regularized incidence correction.
    fsc, _, green, _ = s.season(SCENES[2])
    july = np.maximum(0., normal @ [.114, -.667, .736])
    albedo = green[idx]*(.736*normal[:, 2] + .4)/(july + .4)
    control = np.column_stack((np.ones(len(idx)), distance/1000., s.green[idx], s.bright[idx],
                               s.cover[idx], np.log(np.maximum(albedo, 50.))))
    r, g, b = s.rgb[idx].T
    obs = np.column_stack(((r + 2*g + b)*.25, np.log((r + 1)/(b + 1))))
    dry = (fsc[idx] < .25) & (s.green[idx] < .4) & ~s.white[idx]
    groups = {
        "Middle": (distance > 6250) & (distance < 8800) & (x > 400) & (x < 592) & (y < 665),
        "Left": (distance > 4100) & (distance < 9500) & (x < 400),
        "Crest": (distance >= 1000) & (distance < 2710) & (y < 737),
        "Shoulder": distance < 1000,
    }

    def solve(light, mask):
        return np.stack([partial_correlations(light, obs, control, mask & region)
                         for region in groups.values()])

    def best(score):
        index = np.argmax(score[:-1])
        return "%d/%d (%.3f)" % (*poses[index], score[index])

    fit = solve(beam, dry)
    score = fit.mean(axis=(0, 1))
    choice = np.flatnonzero((poses[:, 0] == 252) & (poses[:, 1] == 32))[0]
    print("Best grid azimuth/elevation", best(score), "mean partial r at 220/47 and 252/32",
          np.round(score[[-1, choice]], 3))
    control_fit = solve(exposed, dry)
    for i, (name, region) in enumerate(groups.items()):
        print(name, np.count_nonzero(region & dry), "brightness and red/blue at 220/47, 252/32",
              np.round(fit[i][:, [-1, choice]].T.ravel(), 3),
              "without cast shadows at 252/32", np.round(control_fit[i, :, choice], 3),
              "best omitting group", best(np.delete(fit, i, 0).mean(axis=(0, 1))))
    for step in (16, 24, 32, 48):
        part = (x//step + y//step) % 2
        print("Checkerboard", step,
              [best(solve(beam, dry & (part == i)).mean(axis=(0, 1))) for i in range(2)])

    image = photo()
    for x0, y0, w, h in ((220, 753, 20, 19), (357, 771, 24, 16),
                         (260, 730, 12, 23), (334, 736, 12, 20)):
        print("Coaming", x0, y0, "median", np.median(image[y0:y0+h, x0:x0+w].mean(axis=-1)))
    print("Sun in glider frame", (axes(310.25, 0., 32.27).T @ vectors[:, choice]).round(3))


if __name__ == "__main__":
    run()
