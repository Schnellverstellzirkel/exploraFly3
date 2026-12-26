"""Display-referred colour comparisons in float64. No image output.

Use native sRGB D65 as the CIELAB reference white. No adaptation to the
ICC D50 profile connection space is performed on either input.
"""
from pathlib import Path
import sys

import numpy as np
from PIL import Image

FILES = {"olden": "1000154371.jpg", "vatn": "1000154367.jpg", "tafjord": "1000154368.jpg"}

# IEC sRGB primaries, normalised for x=.3127 y=.3290 D65.
RGB_XYZ = np.array([[.4123907992659595, .3575843393838780, .1804807884018343],
                    [.2126390058715104, .7151686787677560, .0721923153607337],
                    [.0193308187155918, .1191947797946259, .9505321522496606]])
D65 = RGB_XYZ.sum(axis=1)
Y = RGB_XYZ[1]
# Ottosson's 2021 matrices accept linear sRGB and return Oklab.
RGB_LMS = np.array([[.4122214708, .5363325363, .0514459929],
                    [.2119034982, .6806995451, .1073969566],
                    [.0883024619, .2817188376, .6299787005]])
LMS_OK = np.array([[.2104542553, .7936177850, -.0040720468],
                   [1.9779984951, -2.4285922050, .4505937099],
                   [.0259040371, .7827717662, -.8086757660]])


def linear(code):
    x = np.asarray(code, dtype=float)
    return np.where(x < .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4)


def srgb(light):
    x = np.maximum(0., light)
    return np.where(x < .0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - .055)


def lab(rgb):
    xyz = (np.asarray(rgb, dtype=float) @ RGB_XYZ.T) / D65
    d = 6 / 29
    f = np.where(xyz > d ** 3, np.cbrt(xyz), xyz / (3 * d * d) + 4 / 29)
    x, y, z = np.moveaxis(f, -1, 0)
    return np.stack((116 * y - 16, 500 * (x - y), 200 * (y - z)), axis=-1)


def oklab(rgb):
    return np.cbrt(np.asarray(rgb, dtype=float) @ RGB_LMS.T) @ LMS_OK.T


def delta00(ref, test, parts=False):
    """CIEDE2000 with parametric weighting factors set to one."""
    l1, a1, b1 = np.moveaxis(np.asarray(ref, dtype=float), -1, 0)
    l2, a2, b2 = np.moveaxis(np.asarray(test, dtype=float), -1, 0)
    c_mean = .5 * (np.hypot(a1, b1) + np.hypot(a2, b2))
    g = .5 * (1 - np.sqrt(c_mean ** 7 / (c_mean ** 7 + 25 ** 7)))
    a1, a2 = (1 + g) * a1, (1 + g) * a2
    c1, c2 = np.hypot(a1, b1), np.hypot(a2, b2)
    h1 = np.mod(np.degrees(np.arctan2(b1, a1)), 360.)
    h2 = np.mod(np.degrees(np.arctan2(b2, a2)), 360.)
    neutral = c1 * c2 == 0
    wrapped = np.abs(h2 - h1) > 180. + 1.e-12
    dh = np.where(wrapped, h2 - h1 - np.copysign(360., h2 - h1), h2 - h1)
    h = h1 + h2
    mean_h = np.where(neutral, h, .5 * np.where(wrapped, h + np.where(h < 360, 360., -360.), h))
    mean_c = .5 * (c1 + c2)
    mean_l = .5 * (l1 + l2)
    cos = lambda x: np.cos(np.radians(x))
    t = (1 - .17 * cos(mean_h - 30.) + .24 * cos(2 * mean_h)
         + .32 * cos(3 * mean_h + 6.) - .20 * cos(4 * mean_h - 63.))
    angle = 60. * np.exp(-((mean_h - 275.) / 25.) ** 2)
    rt = -2 * np.sin(np.radians(angle)) * np.sqrt(mean_c ** 7 / (mean_c ** 7 + 25 ** 7))
    d = (mean_l - 50.) ** 2
    dl = (l2 - l1) / (1. + .015 * d / np.sqrt(d + 20.))
    dc = (c2 - c1) / (1. + .045 * mean_c)
    dh = 2 * np.sqrt(c1 * c2) * np.sin(np.radians(.5 * dh)) / (1. + .015 * mean_c * t)
    ch = np.maximum(0., dc ** 2 + dh ** 2 + rt * dc * dh)
    distance = np.sqrt(dl ** 2 + ch)
    if parts:
        return distance, dl, np.sqrt(ch)
    return distance


def check(dataset):
    # Sharma, Wu and Dalal published 34 cases including antipodal hue,
    # nearly neutral colours and a branch discontinuity near 180 degrees.
    values = np.loadtxt(dataset)
    if values.shape != (34, 7):
        raise ValueError(f"Unexpected reference file {dataset}")
    p, q, ref = values[:, :3], values[:, 3:6], values[:, 6]
    actual = delta00(p, q)
    diff = np.abs(actual - ref)
    print(f"34 Sharma pairs, largest absolute error {diff.max():.8g}")
    assert diff.max() <= 5.01e-5
    assert np.max(np.abs(actual - delta00(q, p))) < 5e-12
    assert np.all(delta00(p, p) == 0)
    code = np.arange(256.) / 255.
    assert np.max(np.abs(srgb(linear(code)) - code)) < 1e-14
    assert np.max(np.abs(lab([[0, 0, 0], [1, 1, 1]]) - [[0, 0, 0], [100, 0, 0]])) < 1e-10
    assert np.max(np.abs(oklab([1, 1, 1]) - [1, 0, 0])) < 1e-7
    print("All 256 sRGB codes, D65 and black endpoints pass")
    from io import BytesIO
    from PIL import ImageCms
    for name in FILES.values():
        p = next(Path(".codex-attachments").glob("**/" + name))
        with Image.open(p) as im:
            profile = ImageCms.ImageCmsProfile(BytesIO(im.info['icc_profile']))
            label = ImageCms.getProfileDescription(profile).strip()
            print(p.name, im.size, label)
            assert label == "sRGB"


if __name__ == "__main__":
    check(sys.argv[1])
