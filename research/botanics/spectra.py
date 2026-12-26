"""Reproduce the broadband observations from published vector plots.

Run from the root with .cache/botanics prepared as in README.md. No source
spectra, copyrighted figures, photos, or lookup textures are redistributed.
"""
from pathlib import Path
import numpy as np
import pymupdf

path = Path('.cache/botanics')
doc = pymupdf.open(path / 'jarvselja.pdf')
cmf = np.loadtxt(path / 'CIE_xyz_1931_2deg.csv', delimiter=',')
d65 = np.loadtxt(path / 'CIE_std_illum_D65.csv', delimiter=',')
wl = cmf[:, 0]
# CIE XYZ to linear sRGB under D65, W3C CSS Color 4, §19.
rgb = np.array([[12831 / 3959, -329 / 214, -1974 / 3959],
                [-851781 / 878810, 1648619 / 878810, 36519 / 878810],
                [705 / 12673, -2585 / 12673, 705 / 667]])
weights = (rgb @ cmf[:, 1:].T) * np.interp(wl, *d65.T)
weights /= weights.sum(axis=1, keepdims=True)


def curves(page, frame, paths, ymax=.6, xmin=400, xmax=1050):
    """Units follow Järvselja report Fig 6.x axes. Drop legend strokes."""
    drawing = doc[page - 1].get_drawings()
    border = drawing[frame]['rect']
    samples = []
    for line in paths:
        items = drawing[line]['items']
        if items[1][1].x < items[0][1].x:
            items = items[1:]
        data = np.array([items[0][1]] + [item[2] for item in items])
        x = xmin + (xmax - xmin) * (data[:, 0] - border.x0) / border.width
        y = ymax * (border.y1 - data[:, 1]) / border.height
        assert np.all(np.diff(x) >= 0)
        samples.append(np.interp(wl, x, y))
    return np.array(samples)


def observations():
    # Order everywhere is Norway spruce, Scots pine, silver birch stand.
    # Angular reflectance for CHRIS 5703, 5705, 5707 (Fig 6.48/37/26).
    directional = np.array([
        curves(48, 36, [76, 116, 194], .45, 400, 1100),
        curves(42, 32, [72, 112, 190], .35, 400, 1100),
        curves(35, 150, [190, 230, 308], .60, 400, 1100)])
    # UAVSpec 2008 then 2007 (Fig 6.47/36/25).
    nadir = np.array([
        curves(47, 142, [184, 226], .25, 300, 1100),
        curves(41, 102, [144, 186], .26, 300, 1100),
        curves(35, 30, [74, 118], .50, 300, 1100)])
    # Diffuse fraction in acquisition order (Fig 6.2).
    diffuse = curves(22, 18, [19, 22, 21], .50)
    # Stem and branch bark (Fig 6.45/34/21).
    bark = np.array([
        curves(46, 98, [142, 182]),
        curves(40, 104, [134, 156], .80),
        curves(33, 32, [56, 57], .80)])
    # Needle *bunches*, then lower and upper leaf and transmission (6.44/33/18).
    conifer = np.array([curves(46, 28, [68])[0], curves(40, 28, [70])[0]])
    birch = curves(31, 54, [129, 130, 196], 1.)
    birch[2] = 1. - birch[2]
    # Understorey (6.46/35/24).
    floor = np.array([curves(47, 28, [68, 110]), curves(41, 28, [48, 70]),
                      curves(34, 90, [111, 132])])
    return dict(nadir=nadir, directional=directional, diffuse=diffuse,
                bark=bark, conifer=conifer, birch=birch, floor=floor)


if __name__ == '__main__':
    np.set_printoptions(precision=5, suppress=True)
    for name, spectra in observations().items():
        print(f'{name} linear sRGB D65')
        print(spectra @ weights.T)
        print('550 nm', spectra[..., wl == 550].squeeze())
