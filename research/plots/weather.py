#!/usr/bin/env python3
"""Check acquisition geometry, quality flags and residual incidence bias.

Read the survey terms emitted by plots-weather. Download only public metadata
and the aerosol / classification samples that intersect the 4096 m square.
"""
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET

import numpy as np
import tifffile

from colour import convolve, fit, lauchstaedt

base = Path(".cache/plots")
scenes = ("S2A_32VLP_20180606_1_L2A", "S2B_32VLP_20180701_1_L2A", "S2A_32VLP_20180726_1_L2A")


def download(name, url, start=0, size=None):
    target = base / name
    if not target.exists():
        cmd = ["curl", "-fsSL", "--retry", "2", "--max-filesize", "2000000"]
        if size:
            cmd.extend(["--range", f"{start}-{start+size-1}"])
        data = subprocess.check_output([*cmd, url])
        if size and len(data) != size:
            raise ValueError(f"{name} requires byte ranges")
        target.write_bytes(data)
    return target.read_bytes()


def terms(scene, asset, url):
    def part(label, start, size):
        return download(f"{scene}-{asset}.{label}", url, start, size)

    with tifffile.TiffFile(BytesIO(part("head", 0, 32768))) as tif:
        page = tif.pages[0]
        # The STAC item lists a 20 m AOT grid. Actual files have a 60 m pixel.
        m = int(page.tags[33550].value[0])
        width = page.tilewidth
        assert page.shape == (109800//m, 109800//m) and width == page.tilelength
        x0, x1 = 82000 // m, (86096+m-1) // m
        y0, y1 = 49904 // m, (54000+m-1) // m
        values = np.zeros((y1-y0, x1-x0), page.dtype)
        for ty in range(y0//width, (y1-1)//width+1):
            for tx in range(x0//width, (x1-1)//width+1):
                n = ty*((page.shape[1]+width-1)//width)+tx
                tile = part("tile"+str(n), page.dataoffsets[n], page.databytecounts[n])
                grid = page.decode(tile, n)[0].reshape((width, width))
                xl, xr = max(x0, tx*width), min(x1, (tx+1)*width)
                yl, yr = max(y0, ty*width), min(y1, (ty+1)*width)
                values[yl-y0:yr-y0, xl-x0:xr-x0] = grid[
                    yl-ty*width:yr-ty*width, xl-tx*width:xr-tx*width]
    return values[(54000-y)//m-y0, (82000+x)//m-x0]


def vector(azi, zenith):
    # Approximate UTM zone 32 grid convergence near Olden, about -2 degrees.
    a = np.radians(azi+2.)
    v = np.radians(zenith)
    return np.array([np.sin(a)*np.sin(v), np.cos(a)*np.sin(v), np.cos(v)])


def geometry(scene, url):
    text = download(f"{scene}.xml", url).decode()
    # This mirror has a truncated quality indicator tail in one file.
    # Require the entire independent XML element for the geometric terms.
    angles = ET.fromstring(re.search(r"<Tile_Angles[^>]*>.*?</Tile_Angles>", text, re.S)[0])
    sun = angles.find("Mean_Sun_Angle")
    light = vector(float(sun.findtext("AZIMUTH_ANGLE")), float(sun.findtext("ZENITH_ANGLE")))
    # Nearest 5 km grid node at E385000 N6850000. Green channel detector 10.
    detector = angles.find("Viewing_Incidence_Angles_Grids[@bandId='2'][@detectorId='10']")

    def angle(direction):
        scale = detector.find(direction)
        assert scale.findtext("COL_STEP") == scale.findtext("ROW_STEP") == "5000"
        return float(scale.findall(".//VALUES")[10].text.split()[17])

    return light, vector(angle("Azimuth"), angle("Zenith"))


def residual(q, groups):
    k = np.unique(groups, return_inverse=True)[1]
    return q-(np.bincount(k, weights=q)/np.bincount(k))[k]


def quantiles(q):
    return np.round(np.percentile(q, [5, 50, 95], axis=-1), 4)


terms_file = np.loadtxt(base/"weather.tsv", skiprows=1).T
x, y = terms_file[:2].astype(int)
group, east, north = terms_file[[3, 6, 7]]
normal = np.array([-east, -north, np.ones_like(east)])
normal /= np.linalg.norm(normal, axis=0)
wl, reference, _ = lauchstaedt()
matrices = {}
for sensor in ("S2A", "S2B"):
    sx, sy = convolve(wl, reference, sensor)
    matrices[sensor] = fit(sx[:, :3], sy, .001**2*len(sx))
for i, scene in enumerate(scenes):
    url = f"https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/{scene}"
    item = json.loads(download(f"{scene}.json", url))
    assert item["properties"]["earthsearch:boa_offset_applied"]
    assets = item["assets"]
    sun, view = geometry(scene, assets["granule_metadata"]["href"])
    mu, nu = sun @ normal, view @ normal
    angle = np.arccos(sun @ view)
    k = ((np.pi/2-angle)*np.cos(angle)+np.sin(angle))/(mu+nu)-np.pi/4
    thick = .058/.1306
    direct = (1.+thick*k)/(1.+thick*.1891844)
    hemi = (1.5664215+nu*(46.095286-nu*50.77705))/(1+nu*(37.796742+nu*96.70854))
    sky = (1.+thick*hemi)/(1.+thick*.1891844)
    dn = terms_file[8+4*i:12+4*i]*.0001
    red, green, blue, nir = dn
    ndvi = (nir-red)/(nir+red)
    rgb = matrices[scene[:3]] @ dn[:3]
    log = np.log(np.maximum(np.array([.2126, .7152, .0722]) @ rgb, .002))
    scl = terms(scene, "scl", assets["scl"]["href"])
    aot = terms(scene, "aot", assets["aot"]["href"])*.001
    print(scene, "AOT", quantiles(aot), "SCL", np.unique(scl, return_counts=True))
    print("Solar cosine", quantiles(mu), "Ross factors", quantiles(direct), quantiles(sky))
    print("Mean RGB", rgb.mean(axis=-1).round(5), "NDVI", quantiles(ndvi), "NIR", quantiles(nir))
    for label, groups in [("all", np.zeros_like(group)), ("NDVI", (25*ndvi).astype(int)),
                          ("zones", group), ("both", group*100+(25*ndvi).astype(int))]:
        inc, light = residual(mu, groups), residual(log, groups)
        print(label, "log slope", round(inc @ light/(inc @ inc), 4),
              "corr", round(np.corrcoef(inc, light)[0, 1], 4), "RMS", round(np.std(light), 4))
