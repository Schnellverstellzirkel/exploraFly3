#!/usr/bin/env python3
"""Compare measured Sentinel-2A bands with a D65 2° colorimetric reference.
Uses numerical spectrometer data, independent of flight imagery and renderer.
"""
import csv
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile

import numpy as np

work = Path(".cache/plots/audit")
# sRGB primaries and D65 2° white. See README for matrix derivations.
xyz_rgb = np.array([[3.2404542, -1.5371385, -.4985314],
                    [-.9692660, 1.8760108, .0415560],
                    [.0556434, -.2040259, 1.0572252]])


def response(sensor):
    with zipfile.ZipFile(work / "srf.xlsx") as z:
        strings = ["".join(v.itertext()) for v in ET.fromstring(z.read("xl/sharedStrings.xml"))]
        sheet = {"S2A": 2, "S2B": 3}[sensor]
        rows = ET.fromstring(z.read(f"xl/worksheets/sheet{sheet}.xml")).findall(".//{*}row")
        index = [0,4,3,2,8]
        assert [strings[int(rows[0][i].findtext("{*}v"))] for i in index] == [
            "SR_WL", *(f"{sensor}_SR_AV_B{i}" for i in (4,3,2,8))
        ]
        x = np.array([[float(r[i].findtext("{*}v")) for i in index] for r in rows[1:962]])
    assert np.all(np.diff(x[:,0]) == 1)
    sr = x[:,1:]
    return x[:,0], sr / sr.sum(0)


def nash():
    with (work / "nash.csv").open(newline="") as f:
        r = csv.reader(f)
        wave = np.array([int(key.split("_")[0]) for key in next(r)[9:]])
        n = np.searchsorted(wave, 1000)
        wave = wave[:n]
        rows = [row for row in r if "NA" not in row[9:9+n]]
        x = np.array([row[9:9+n] for row in rows], dtype=float) / 100
    return wave, x, np.array([row[1] for row in rows])


def lauchstaedt():
    with (work / "germ.csv").open(newline="") as f:
        names = next(csv.reader(f))[1:]
        data = np.loadtxt(f, delimiter=",", max_rows=600)
    wave = data[:,0]
    spectra = data[:,1:].T
    return wave, spectra, np.array([k[-10:] for k in names])


def convolve(wave, sample, sensor="S2A"):
    xyz = np.loadtxt(work / "CIE_xyz_1931_2deg.csv", delimiter=",")
    daylight = np.loadtxt(work / "CIE_std_illum_D65.csv", delimiter=",")
    wl, bands = response(sensor)
    cie = xyz[:,1:] * np.interp(xyz[:,0],daylight[:,0],daylight[:,1])[:,None]
    rgb = cie @ xyz_rgb.T
    rgb /= rgb.sum(0)
    ref = np.array([np.interp(xyz[:,0],wave,row) for row in sample]) @ rgb
    s2 = np.array([np.interp(wl,wave,row) for row in sample]) @ bands
    return s2, ref


def aster():
    # Sovdat et al., visible-band transform with irradiance ratios. Remove
    # their display exposure and normalize flat reflectors to neutral RGB.
    xyz = np.array([[.268,.361,.371],[.24,.587,.174],[1.463,-.427,-.043]])
    m = (xyz_rgb @ xyz @ np.diag([1,.939,.779]))[:,::-1]
    return m / m.sum(1)[:,None]


def score(label, estimate, ref):
    print(label)
    print("  mean RGB", estimate.mean(0).round(5), "bias", (estimate-ref).mean(0).round(5))
    print("  RMS per channel", np.sqrt(np.mean((estimate-ref)**2,0)).round(5),
          "total", round(np.sqrt(np.mean((estimate-ref)**2)),6))


def fit(bands, rgb, prior=1.e-3):
    # Preserve a neutral grey axis, penalize off-diagonal weights under
    # independent additive detector noise. White-preserving ridge fit.
    m0 = np.eye(3,bands.shape[1])
    Q = np.eye(bands.shape[1])
    Q -= 1 / len(Q)
    x = bands @ Q
    w = np.linalg.solve(x.T @ x + prior*np.eye(len(Q)), x.T @ (rgb-bands[:,:3]))
    return m0 + (Q @ w).T


if __name__ == "__main__":
    wavelength, reflectance, blocks = nash()
    s2, target = convolve(wavelength, reflectance)
    print("Nash", len(reflectance), "plots, blocks", np.unique(blocks))
    print("Reference mean RGB", target.mean(0).round(5))
    print("S2 DN quantiles", np.percentile(s2*1e4, [1,25,50,75,99], axis=0).round(1))
    score("Direct R G B", s2[:,:3], target)
    score("ASTER", s2[:,:3] @ aster().T, target)
    wl, field, dates = lauchstaedt()
    sx, sy = convolve(wl, field)
    print("Bad Lauchstaedt", len(field), "records", len(np.unique(dates)), "dates")
    print("S2 DN quantiles", np.percentile(sx*1e4, [1,25,50,75,99], axis=0).round(1))
    score("Direct R G B", sx[:,:3], sy)
    score("ASTER", sx[:,:3] @ aster().T, sy)
    for count in (3,4):
        for noise in (.001,.003,.006):
            m = fit(sx[:,:count], sy, noise**2*len(sx))
            print(m.round(7))
            score(f"{count} channels DE->UK sigma {noise}", s2[:,:count] @ m.T, target)
            test = np.zeros_like(sy)
            for block in np.unique(dates):
                keep = dates != block
                m = fit(sx[keep,:count], sy[keep], noise**2*keep.sum())
                test[~keep] = sx[~keep,:count] @ m.T
            score(f"{count} channels leave-date-out DE sigma {noise}", test, sy)
    sx, sy = convolve(wl, field, "S2B")
    s2, target = convolve(wavelength, reflectance, "S2B")
    m = fit(sx[:,:3], sy, .001**2*len(sx))
    print("S2B grass transform")
    print(m.round(7))
    score("S2B direct R G B", s2[:,:3], target)
    score("S2B 3 channels DE->UK sigma .001", s2[:,:3] @ m.T, target)

