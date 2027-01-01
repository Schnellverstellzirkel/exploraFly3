"""Log green reflectance variation on the survey and replayed surfaces.

Run from the root with NumPy, SciPy, tifffile and zstd. With no arguments
use the local inputs of research/geology/reflectance.py. For a renderer
probe pass north or lift and one or more matching material .f32 files.
The first file determines the shared selection for that pose.

Contains modified Copernicus Sentinel data (2018). Heights adapted from
Kartverket, CC BY 4.0. See assets/SOURCES.md.
"""

from pathlib import Path
import runpy
import subprocess
import sys

import numpy as np
from scipy import ndimage

LAGS = (10, 20, 40, 80, 160, 320)
POSES = {
    "north": (290.91720, -18738.34364, 83.702405, 1.540550, -.776558),
    "lift": (550., -15800., 112., -6., -4.),
}


def semideviation(delta):
    return np.sqrt(.5*np.mean(delta**2))


def survey(name, east, north, row):
    # Repeat the bare-rock selection and flat incidence correction
    # from the geology study. Compute differences before pooling.
    band = runpy.run_path("research/geology/reflectance.py")["band"]
    b, g, r, nir, swir = [band(row, f"B{i:02d}") for i in [2, 3, 4, 8, 11]]
    field = np.memmap(Path(".cache/geology")/(name+"-h.f32"), np.float32, "r",
                      shape=(4096, 4096))
    x = (381920-east)//10 + 2048
    y = (6900000-row*10240-north)//10 + 2048
    f = field[y-1024:y+1, x:x+1025][::-1]
    a, c, d, z = f[:-1, :-1], f[:-1, 1:], f[1:, :-1], f[1:, 1:]
    h = (a+c+d+z)*.25
    dx = (c+z-a-d)*.05
    dy = (a+c-d-z)*.05
    nz = 1/np.sqrt(1+dx*dx+dy*dy)
    inc = np.maximum(0., (.736-.114*dx+.667*dy)*nz)
    normal = np.stack([-dx*nz, -dy*nz, nz], axis=-1)
    ndvi = (nir-r)/np.maximum(1, nir+r)
    ndsi = (g-swir)/np.maximum(1, g+swir)
    bare = ((h > 850) & (inc > .4) & (nz > .4) & (ndsi < .1) & (nir > 600)
            & (swir > 600) & (ndvi > -.1) & (ndvi < .20) & (g > 200))
    rgb = np.stack([r, g, b], axis=-1)*(.0001136/(inc[:, :, None]+.4))
    print(name, "samples", bare.sum(), "median", np.median(rgb[bare], axis=0).round(4))
    green = np.maximum(.005, rgb[:, :, 1])
    for lag in LAGS:
        delta = []
        for axis in (0, 1):
            stride = lag//10
            i = [slice(None), slice(None)]
            j = i.copy()
            i[axis], j[axis] = slice(None, -stride), slice(stride, None)
            i, j = tuple(i), tuple(j)
            match = (bare[i] & bare[j] & ((normal[i]*normal[j]).sum(axis=2) > .98)
                     & (abs(ndvi[i]-ndvi[j]) < .05))
            delta.append(np.log(green[i][match]/green[j][match]))
        diff = np.concatenate(delta)
        print(lag, len(diff), round(semideviation(diff), 4))


def rays(data, pose):
    # Probe stride 2 samples (1,1), (3,1), ... in the original lens.
    east, north, az, el, roll = pose
    heading, pitch, bank = np.radians([az, el, roll])
    x = np.array([np.cos(heading), -np.sin(heading), 0.])
    f = np.cross([0, 0, 1.], x)*np.cos(pitch) + [0., 0., np.sin(pitch)]
    r = x*np.cos(bank) - np.cross(x, f)*np.sin(bank)
    u = np.cross(r, f)
    distance = data[:, :, 1, 3]
    normal = data[:, :, 5, :3]
    h, w = distance.shape
    scale = np.tan(np.radians(35.301003/2.))/h
    i, j = np.mgrid[:h, :w]*2 + 1.5
    ray = f + scale*((j-w)[:, :, None]*r - (i-h)[:, :, None]*u)
    axial = 1./np.linalg.norm(ray, axis=2)
    ray *= axial[:, :, None]
    xy = ray[:, :, :2]*distance[:, :, None] + [20480+east, 20480+north]
    cosine = np.maximum(.18, -(ray*normal).sum(axis=2))
    footprint = distance*scale*axial*np.sqrt(axial/cosine)
    raw = subprocess.check_output(["zstd", "-qcd", "assets/fjord.veg"])
    cells = np.frombuffer(raw, "<u2").reshape(4096, 4096)
    ndvi = ndimage.map_coordinates(((cells >> 4) & 15)*np.float32(1/15),
                                   xy[:, :, ::-1].transpose(2, 0, 1)*.1-.5,
                                   order=1, mode="nearest")
    return xy, footprint, ndvi


def replay(view, paths):
    frames = [np.memmap(path, np.float32, "r", shape=(379, 1097, 8, 4)) for path in paths]
    a = frames[0]
    xy, pitch, ndvi = rays(a, POSES[view])
    n = a[:, :, 5, :3]
    exposed = ((a[:, :, 3, 3] == 1) & (a[:, :, 7, 0] < .05)
               & (a[:, :, 7, 1] < .05) & (a[:, :, 5, 3] < .1))
    if view == "north":
        box = np.s_[46:96, 85:161]
        selected = exposed[box]
        print("crag", selected.sum(), "median pitch", round(np.median(pitch[box][selected]), 3))
        for path, frame in zip(paths, frames):
            green = frame[box][:, :, 4, 1][selected]
            print(path, "green mean and sd", np.round([green.mean(), green.std()], 4))
    use = exposed & (pitch > 2.5) & (pitch < 8.) & (n[:, :, 2] > .12)
    y, x = np.nonzero(use)
    segments = []
    for axis in (0, 1):
        for step in (1, 2, 3, 4, 5, 8, 10, 12, 16, 24, 32, 48):
            u, v = x + axis*step, y + (1-axis)*step
            valid = (u < use.shape[1]) & (v < use.shape[0])
            i, j = (y[valid], x[valid]), (v[valid], u[valid])
            match = use[j] & ((n[i]*n[j]).sum(axis=1) > .98) & (abs(ndvi[i]-ndvi[j]) < .05)
            first = np.ravel_multi_index(i, use.shape)[match]
            second = np.ravel_multi_index(j, use.shape)[match]
            distance = np.linalg.norm(xy[i][match]-xy[j][match], axis=1)
            segments.append(np.c_[first, second, distance])
    segments = np.vstack(segments)
    green = [np.log(np.maximum(.001, a[:, :, 4, 1].ravel())) for a in frames]
    print("lag count", *paths)
    for lag in LAGS:
        mask = (segments[:, 2] >= .82*lag) & (segments[:, 2] < 1.25*lag)
        i, j = segments[mask, :2].astype(int).T
        print(lag, len(i), *(round(semideviation(a[i]-a[j]), 4) for a in green))


if __name__ == "__main__":
    if len(sys.argv) == 1:
        survey("fjord", 397000, 6879200, 2)
        survey("olden", 379200, 6845000, 5)
    elif len(sys.argv) > 2 and sys.argv[1] in POSES:
        replay(sys.argv[1], sys.argv[2:])
    else:
        raise SystemExit("variogram.py [north|lift F32 [F32 ...]]")
