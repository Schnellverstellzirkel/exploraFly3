"""Numerically test colour response on three sets of 24 measured patches."""
from pathlib import Path
from xml.etree import ElementTree as XML
from zipfile import ZipFile
import numpy as np
from chroma import transform, grey, toe, sensor
from photometry import weights

data = Path('.cache/optics')
mat = np.array([[.4124564,.3575761,.1804375],
                [.2126729,.7151522,.0721750],
                [.0193339,.1191920,.9503041]])
ill = mat.sum(axis=1)


def spectra():
    nominal = np.loadtxt(data/'checker.csv', delimiter=',', skiprows=3, usecols=range(25))
    yield 'Ohta', nominal
    with ZipFile(data/'checker.xlsx') as z:
        strings = [v[0].text or '' for v in XML.fromstring(z.read('xl/sharedStrings.xml'))]
        rows = XML.fromstring(z.read('xl/worksheets/sheet1.xml')).find('{*}sheetData')
        names = [strings[int(c[0].text)] for c in rows[3]]
        rows = np.array([[float(c[0].text) for c in r] for r in rows[12:413]])
    for tag in ('','small_'):
        order = [names.index(f'{tag}{i}') for i in range(24)]
        reflectance = rows[:,order]/rows[:,1:2]
        yield tag.strip('_') or 'big', np.c_[rows[:,0], reflectance]


def patches():
    cie = np.loadtxt(data/'CIE_xyz_1931_2deg.csv', delimiter=',')
    d65 = np.loadtxt(data/'CIE_std_illum_D65.csv', delimiter=',')
    nm = np.arange(380,781)
    q = cie[nm-360,1:]*d65[nm-300,1:]
    # Force an ideal diffuse reflector to display white, including the
    # small tail outside the shared spectral range of all measurements.
    q *= ill/q.sum(axis=0)
    for name, table in spectra():
        samples = np.array([np.interp(nm, table[:,0], row) for row in table[:,1:].T])
        yield name, samples @ q @ np.linalg.inv(mat.T)


def lab(rgb):
    xyz = rgb @ mat.T / ill
    f = np.where(xyz > (6/29)**3, np.cbrt(xyz), (29/6)**2 * xyz/3 + 4/29)
    return np.stack((116*f[...,1]-16, 500*(f[...,0]-f[...,1]), 200*(f[...,1]-f[...,2])), -1)


def errors(ref, shots):
    target = lab(ref)[:18,1:]
    got = lab(shots)[:18,1:]
    chroma = np.linalg.norm(got,axis=-1).sum()/np.linalg.norm(target,axis=-1).sum()
    delta = np.linalg.norm(got-target,axis=-1)
    return np.r_[100*chroma,delta.mean(),delta.max()]


def run():
    for name, chart in patches():
        print('Chart',name, 'neutral row Y', np.round(chart[-6:] @ weights,3))
        # A Lambertian surface with this reflectance reads as meter grey.
        x = chart*grey/(np.pi*12.5/250)
        for mode in ['old','per','gpr','secant','secant-flat',
                     'blend50','blend70','blend80','top50','top70','top80','top90','mix70','mix80']:
            values = errors(chart, transform(x, mode))
            print(f'{mode:14}',values.round(2))


if __name__ == '__main__':
    run()
