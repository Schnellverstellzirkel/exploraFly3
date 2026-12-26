"""Numerical checks of public elevation and lake geometry. No image output."""

from pathlib import Path
import hashlib
import json
import os
import subprocess
import sys
import urllib.parse

import numpy as np
from scipy import ndimage
import tifffile


def fetch():
    url = "https://hoydedata.no/arcgis/rest/services/DTM/ImageServer/exportImage"
    cases = [
        ("vatnDTM", 25832, 389440, 6873900, 1024, 1, "c752a5d2fd680eede6196dda12eca9e37431de26c0648608c677d2716a533ec0"),
        ("oldenDTM", 25832, 384000, 6847200, 1024, 1, "65a343916e070286858a1c1f86d8beaeb2618b6bd83740820068d75cc9e3e94f"),
        ("native", 25833, 75684, 6898495, 1280, 1, "9ad4fac402ed3a0992f2ec80e5f872273ae6cf855dbd15a3b236d1107e672813"),
        ("fj-core", 25832, 394435, 6876635, 512, 10, "c3fdd503b7ad0e739142cd0aa4f792b659dcf6aec928dbc19e85e82b407e4404"),
        ("ol-core", 25832, 376635, 6842435, 512, 10, "05f9888edfb3acf2472a4eff5100e459b2163f79b951ba7ab855adb760be08f8"),
    ]
    for name, sr, x, y, n, spacing, digest in cases:
        path = Path(name + ".tif")
        if not path.exists():
            bbox = f"{x},{y},{x+n*spacing},{y+n*spacing}"
            endpoint = (
                f"{url}?bbox={bbox}&bboxSR={sr}&imageSR={sr}&size={n},{n}"
                "&format=tiff&pixelType=F32&interpolation=RSP_BilinearInterpolation&f=image"
            )
            subprocess.run(["curl", "-fsSL", "--retry", "3", endpoint, "-o", path], check=True)
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"{path} differs from the checked source")
    # NVE N50 polygons are solely an independent check of the surface.
    target = Path("NVE-shapes.json")
    if not target.exists():
        url = "https://kart.nve.no/enterprise/rest/services/Innsjodatabase2/MapServer/5/query"
        args = {
            "geometry": "358715,6824515,417475,6899675", "inSR": 25832,
            "geometryType": "esriGeometryEnvelope", "where": "areal_km2>=0.02",
            "outFields": "navn,hoyde,areal_km2,vatnlnr", "geometryPrecision": 2,
            "outSR": 25832, "returnGeometry": "true", "f": "json",
        }
        endpoint = url + "?" + urllib.parse.urlencode(args)
        subprocess.run(["curl", "-fsSL", "--retry", "3", endpoint, "-o", target], check=True)
    print("NVE snapshot", hashlib.sha256(target.read_bytes()).hexdigest())


def grid(path):
    return np.memmap(path, np.float32, "r", shape=(4096, 4096))


def sample(a, x, y):
    return ndimage.map_coordinates(a, (y, x), order=1, mode="nearest")


def slope(z):
    y, x = np.gradient(z)
    return np.hypot(y, x)


def percentile(a):
    return " ".join(f"{v:5.2f}" for v in np.percentile(a, [50, 90, 99]))


def report(terrain, e, n, path):
    with tifffile.TiffFile(path) as src:
        p = src.pages[0]
        g = src.geotiff_metadata
        assert int(g["ProjectedCSTypeGeoKey"]) == 25832
        assert int(g["GTRasterTypeGeoKey"]) == 1
        assert g["ModelPixelScale"][:2] == [1., 1.]
        x0, y1 = g["ModelTiepoint"][3:5]
        y0 = y1 - p.shape[0]
        z = p.asarray()[::-1]
    y, x = np.indices(z.shape, dtype="f") + .5
    x += x0 - e
    y += y0 - n
    use = (z > 0) & (np.abs(z - ndimage.median_filter(z, 3)) < 12)
    use = ndimage.binary_erosion(use, iterations=12)
    old = sample(grid("../terrain/" + terrain + ".f32"), x*.1 + 2048, y*.1 + 2048)
    base = sample(grid(terrain + "-h.f32"), x*.1 + 2048, y*.1 + 2048)
    steep = slope(ndimage.gaussian_filter(base, 4))
    land = use & (steep > .04)
    print(terrain, path, land.sum(), "terrain samples")
    for name, field in (("DTM 10", old), ("Fused", base)):
        err = z - field
        print(name, "height", percentile(abs(err[land])), "rmse", np.sqrt(np.mean(err[land]**2)))
    assert np.mean((z-base)[land]**2) < np.mean((z-old)[land]**2)
    for a, b in [(.04, .25), (.25, .55), (.55, 1.), (1., 1.7), (1.7, 3.), (3., 50.)]:
        sel = use & (steep > a) & (steep <= b)
        if sel.sum() < 1000:
            continue
        print(f"{a:.2f}–{b:4.2f}", sel.sum(), "err", percentile(abs(err[sel])),
              "rms", round(float(np.sqrt(np.mean(err[sel]**2))), 3),
              "gradient", percentile(slope(err)[sel]))
    for step in (2.5, 5., 10.):
        # Spacing is a divisor of 10 m in the engine grid frame.
        i, j = np.floor(x.min()/step), np.floor(y.min()/step)
        rows, cols = np.mgrid[j:j+1024./step+2, i:i+1024./step+2]
        mesh = sample(z, cols*step-x.min(), rows*step-y.min())
        refined = sample(mesh, x/step-i, y/step-j)
        print(f"grid {step:g} m", "height", percentile(np.abs(z-refined)[land]),
              "rms", np.sqrt(np.mean((z-refined)[land]**2)))
    for k in (1, 2, 4, 8, 16):
        vals = [np.std(ndimage.laplace(ndimage.gaussian_filter(f, k))[land]) for f in (base, z)]
        print("laplacian", k, *vals)


def scan(rings, east, north):
    # Even-odd point-in-polygon for projected survey vertices, including holes.
    for y in north:
        hits = []
        for p in rings:
            a, b = p[:-1], p[1:]
            active = (a[:, 1] > y) != (b[:, 1] > y)
            start, end = a[active], b[active]
            hits.extend(start[:, 0] + (end[:, 0]-start[:, 0]) *
                        (y-start[:, 1]) / (end[:, 1]-start[:, 1]))
        yield np.searchsorted(np.sort(hits), east) % 2 != 0


def outline(features, ids, name, cx, cy, level, original, raw):
    shapes = [f for f in features if f["attributes"]["vatnlnr"] in ids]
    assert len(shapes) == len(ids)
    rings = [np.array(p) for f in shapes for p in f["geometry"]["rings"]]
    pts = np.vstack(rings)
    x, y = np.floor((pts.min(axis=0)-[cx, cy])/10+2048).astype(int)-15
    b, c = np.ceil((pts.max(axis=0)-[cx, cy])/10+2048).astype(int)+15
    east = np.arange(x, b)*10+cx-20480
    north = np.arange(y, c)*10+cy-20480
    mask = np.array(list(scan(rings, east, north)))
    interior = ndimage.binary_erosion(mask, iterations=3)
    print(name, "NVE grid area", mask.sum()*1.e-4)
    legacy = grid("../terrain/" + name + ".f32")
    improved = grid(name + "-h.f32")
    scores = []
    for label, heights, z in (("DTM 10", legacy, level), ("NDH", original, raw),
                              ("Fused", improved, level)):
        region = heights[y:c, x:b]
        wet = abs(region-z) < .19 if name == "fjord" else region <= z+.55
        score = (wet & mask).sum() / (wet | mask).sum()
        scores.append(score)
        print(label, f"area {wet.sum()*1.e-4:.4f}, IoU {score:.4f},",
              "missed core cells", np.count_nonzero(interior & ~wet))
    assert scores[-1] > scores[0]


def verify():
    from pyproj import Transformer
    proj = Transformer.from_crs(25832, 25833, always_xy=True)
    ref = tifffile.imread("vatnDTM.tif")[::-1]
    native = tifffile.imread("native.tif")[::-1]
    row, col = np.mgrid[.5:1024, .5:1024]
    x, y = proj.transform(389440.+col, 6873900.+row)
    delta = abs(sample(native, x-75684.5, y-6898495.5) - ref)
    print("zone 32 vs 33", percentile(delta), np.sqrt(np.mean(delta**2)))
    assert np.percentile(delta, 99) < .5
    nve = json.loads(Path("NVE-shapes.json").read_text())
    assert nve["spatialReference"]["wkid"] == 25832
    for prefix, name, ids, cx, cy, level, raw in [
        ("fj", "fjord", [1959], 397000, 6879200, 799., 799.72),
        ("ol", "olden", [1805, 27288], 379200, 6845000, 33.5, 34.7),
    ]:
        original = np.empty((4096, 4096), np.float32)
        for i, d in enumerate(("SW", "SE", "NW", "NE")):
            x0, y0 = (i % 2)*2048, (i // 2)*2048
            with tifffile.TiffFile(prefix+d+".tif") as tif:
                g = tif.geotiff_metadata
                assert g["ModelTiepoint"][3:5] == [cx+10*x0-20485, cy+10*y0-5]
                assert g["ModelPixelScale"][:2] == [10, 10]
                assert int(g["GTRasterTypeGeoKey"]) == 1
                original[y0:y0+2048, x0:x0+2048] = tif.pages[0].asarray()[::-1]
        checking = tifffile.imread(prefix+"-core.tif")[::-1]
        delta = abs(original[1792:2304, 1792:2304] - checking)
        print(name, "tile intersection peak", delta.max())
        assert delta.max() < .001
        outline(nve["features"], ids, name, cx, cy, level, original, raw)
    report("fjord", 397000, 6879200, "vatnDTM.tif")
    report("olden", 379200, 6845000, "oldenDTM.tif")


if __name__ == "__main__":
    os.chdir(Path(__file__).resolve().parents[2] / ".cache/geology")
    if "--fetch" in sys.argv:
        fetch()
    else:
        verify()
