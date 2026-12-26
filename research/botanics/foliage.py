"""Numerical readings of published species curves and airborne plot means.

Only aggregated numerical values are output. Graph stroke widths limit the
precision of these estimates. See README.md for source papers and limits.
"""
from functools import cache
from xml.etree import ElementTree
from zipfile import ZipFile
import numpy as np
import pymupdf
from spectra import observations, weights, wl, path


def figure(doc, page):
    obj = doc[page - 1].get_images()[0][0]
    px = pymupdf.Pixmap(doc, obj)
    assert px.n == 3
    return np.frombuffer(px.samples, np.uint8).reshape((px.height, px.width, px.n))


def needles():
    # Hovi et al. 2022, Figs S1.6/S1.7. Right plots, 400..700 nm.
    # Average the current-year and one-year-old mean curves. Along the
    # dashed line, ignore missing fragments using interpolation.
    doc = pymupdf.open(path / 'boughs.pdf')
    result = []
    for page, start, ymax in [(13, 793, .4), (14, 796, .3)]:
        plot = figure(doc, page)
        assert plot.shape[:2] == (657, 1378)
        pair = []
        for i in [2, 0]:
            r, g, b = plot.transpose(2, 0, 1)
            mask = (b > r + 40.) & (g > r + 20.) if i == 2 else r > b + 60.
            x, y = [], []
            for col in range(start + 1, 1359):
                rows = np.flatnonzero(mask[150:395, col]) + 150
                if rows.size >= 4 and rows[-1] - rows[0] > 4:
                    x.append(col)
                    y.append((rows[0] + rows[-1]) * .5)
            # If ages are indistinguishable the bands coalesce. In that case
            # sample the local mean curve instead of extrapolating a trend.
            gaps = [start] + x + [1360]
            for a, b in zip(gaps[:-1], gaps[1:]):
                if b - a < 20:
                    continue
                for col in range(a + 1, b):
                    rows = np.flatnonzero(mask[150:395, col]) + 150
                    if rows.size:
                        x.append(col)
                        y.append(rows.mean())
            order = np.argsort(x)
            line = np.interp(start + (1360 - start) * (wl - 400) / 300,
                             np.array(x)[order], np.array(y)[order])
            pair.append(ymax * (394.5 - line) / (394.5 - 7.0))
        result.append(pair)
    return np.array(result)


def plots():
    # Rautiainen et al. 2024 Fig 6a,b: blue dashes of airborne plot means.
    doc = pymupdf.open(path / 'scans.pdf')
    plot = figure(doc, 12)
    assert plot.shape[:2] == (1198, 2067)
    result = []
    for start in [110.5, 1198.5]:
        y, x = np.where(np.all(plot == [31, 119, 180], axis=-1))
        keep = (x > start) & (x < start + 210) & (y < 486) & (y > 250)
        cols = np.unique(x[keep])
        rows = [y[keep & (x == c)].mean() for c in cols]
        line = np.interp(start + 837. * (wl - 350) / 2150, cols, rows)
        result.append((485.5 - line) / 475.)
    return np.array(result)


@cache
def sensor():
    # ESA Sentinel-2 spectral response functions v5, S2A tab, B03 and B04.
    # Use relative sensitivity at 1 nm sampling over the visible spectrum.
    with ZipFile(path / 'srf.xlsx') as source:
        sheet = ElementTree.fromstring(source.read('xl/worksheets/sheet2.xml'))
    rows = sheet.find('{*}sheetData')
    columns = [0, 3, 4]
    assert [rows[0][j].get('r') for j in columns] == ['A1', 'D1', 'E1']
    first = 1 + int(wl[0]) - 300
    records = [[float(r[j].findtext('{*}v')) for j in columns]
               for r in rows[first:first+len(wl)]]
    wavelength, green, red = np.array(records).T
    assert np.array_equal(wl, wavelength)
    m = np.stack((green/green.sum(), red/red.sum()))
    assert np.max(abs(m @ wl - [560,665])) < 2
    return m


def bands(data):
    return data @ sensor().T


if __name__ == '__main__':
    np.set_printoptions(precision=5, suppress=True)
    leaves = needles()
    assert np.abs(leaves[:, 0, wl == 560].ravel() - [.1455, .0875]).max() < .003
    print('Hovi 2022, columns 490, 560, 665 nm')
    print(leaves[..., np.isin(wl, [490., 560., 665.])])
    print('Hovi 2022, spruce and pine needle linear sRGB D65')
    print(leaves @ weights.T)
    print('Rautiainen et al. 2024, conifer and broadleaf plots, linear sRGB D65')
    stands = plots()
    print(stands @ weights.T)
    print('MSI B03, B04 estimates')
    print(bands(stands))
    print('Järvselja MSI B03, B04 estimates')
    observed = bands(observations()['nadir'])
    print(observed)
    # Landscape's low-elevation prior. The location check does not alter it.
    print('Lowland mixture', [.41, .24, .35] @ observed.mean(axis=1))
    source = np.loadtxt(path / 'local.csv', delimiter=',', skiprows=1)
    cover, h, z, nz, _, red, nir = source.T
    dense = (cover >= .90) & (nir > 4.5 * red)
    print('Near level below 490 m', np.sum(dense & (nz > .96) & (z < 490)))
    for name, mask in [('all', dense), ('near level', dense & (nz > .96)),
                       ('near level, tall', dense & (nz > .96) & (h >= 15))]:
        print('Olden', name, mask.sum(), 'MSI B03, B04')
        print(.0001 * np.quantile(source[mask, 4:6], [.1, .5, .9], axis=0))
