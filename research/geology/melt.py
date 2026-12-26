"""Estimate seasonal survival over two 10.24 km Sentinel-2 windows.

Usage after the normal survey bake
    python3 research/geology/melt.py --fetch
    OPENBLAS_NUM_THREADS=1 python3 research/geology/melt.py

Only the five rounded coefficients are used by the game. This check also
fits each site separately to quantify transfer between the two landscapes.
Contains modified Copernicus Sentinel data (2018).
"""

from pathlib import Path
import hashlib
import runpy
import subprocess
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.special import expit
import tifffile


base = Path(__file__).resolve().parents[2]
cache = base / ".cache/geology"
work = cache / "seasonal"
granule = "S2B_32VLP_20180701_1_L2A"
sources = [
    ("fjord", "vatn", 397000, 6879200, 2.5, 2),
    ("olden", "olden", 379200, 6845000, 34.05, 5),
]
hashes = {
    ("vatn", "B03"): "0133a20042b5f820b63dc349e451db12c49d8a8afbda7a371b994d9e4331b280",
    ("vatn", "B11"): "67996bd4d14ac977ded73a7ebd0a4c95017329d5707b9e1aa896235eb63cd77a",
    ("olden", "B03"): "f11ae825d8f7f1657f20ce428496ed0a47a5169dbb58da770326de526b4ba7c9",
    ("olden", "B11"): "5bdb26c25ddbfe08f4edfbc509f2222cfe414a36c14ef974fdad4c24ba39d222",
    ("", "SCL"): "5bddd1678bbe85728f91854bac1f7ea1f7fd4ef90133ec6ecc9aa32a8a231180",
}


def path(site, band):
    return work / site / f"{granule}-{band}.tif"


def fetch():
    loader = runpy.run_path(str(base / "tools/sentinel"))
    for _, site, _, _, _, row in sources:
        folder = work / site
        folder.mkdir(exist_ok=True, parents=True)
        for band, step in (("B03", 1), ("B11", 2)):
            x, y = 8 // step, row // step
            load = loader["partial"]
            load.__globals__["folder"] = folder
            load(granule, band, (x, y, x + 1, y + 1))
    output = path("", "SCL")
    if not output.exists():
        url = f"{loader['base']}/32/V/LP/2018/7/{granule}/SCL.tif"
        temporary = output.with_suffix(".partial")
        subprocess.run(["curl", "-fsSL", "--retry", "3", "--max-time", "90",
                        url, "-o", temporary], check=True)
        temporary.replace(output)


def band(site, name, index):
    with tifffile.TiffFile(path(site, name)) as tif:
        p = tif.pages[0]
        if tif.geotiff_metadata.get("ModelTiepoint")[3:5] != [300000., 6900000.]:
            raise ValueError("Unexpected Sentinel-2 registration")
        tif.filehandle.seek(p.dataoffsets[index])
        chunk = tif.filehandle.read(p.databytecounts[index])
        return p.decode(chunk, index)[0].reshape((1024, 1024)).astype("f")


def smooth(a, b, x):
    q = np.clip((x - a) / (b - a), 0., 1.)
    return q * q * (3. - 2. * q)


def expand(block):
    return block[::-1].repeat(2, axis=0).repeat(2, axis=1)


def window(scl, region, site, cx, cy, water, row):
    x = 8 * 1024 - (cx - 300000) // 10 + 2048
    y = 2048 + (6900000 - cy) // 10 - (row + 1) * 1024
    raw = np.memmap(cache / (region + "-h.f32"), np.float32, "r", shape=(4096, 4096))
    dem = raw[y:y+1025, x:x+1025] - water
    packed = subprocess.check_output(["zstd", "-qcd", base / "assets" / (region + ".veg")])
    v = np.frombuffer(packed, np.uint16).reshape(4096, 4096)[y:y+1024, x:x+1024]
    june = (((v >> 8) & 15) / 15.).astype("f")
    green = (((v >> 4) & 15) / 15.).astype("f")
    brightness = ((v & 15) / 15.).astype("f")
    h = .25 * (dem[:-1, :-1] + dem[1:, 1:] + dem[:-1, 1:] + dem[1:, :-1])
    dy = .05 * (dem[1:, 1:] + dem[1:, :-1] - dem[:-1, 1:] - dem[:-1, :-1])
    dx = .05 * (dem[1:, 1:] - dem[1:, :-1] + dem[:-1, 1:] - dem[:-1, :-1])
    nz = 1. / np.sqrt(1. + dx*dx + dy*dy)
    labels = expand(scl[row*512:(row+1)*512, 4096:4608])
    g = band(site, "B03", 8 + 11 * row)[::-1]
    k = 512 * (row % 2)
    w = expand(band(site, "B11", 4 + 6 * (row // 2))[k:k+512, :512])
    index = (g - w) / np.maximum(g + w, 1.)
    correction = (.776*nz + .4) / (np.maximum(0., (.776 - .12*dx + .62*dy)*nz) + .4)
    target = (.5 + .5 * np.tanh(2.65*index - 1.42)) * smooth(900., 1800., g*correction)
    # Estimate survival only where the early survey contains snow.
    mask = np.isin(labels, [4, 5, 11]) & (h > 400.) & (june > .02)
    print(region, mask.sum(), "clear alpine June snow samples")
    altitude = (.001 * (np.clip(h, 650., 1600.) - 1100.))[mask]
    return np.array([np.ones(mask.sum()), altitude, june[mask] - .5, green[mask],
                     brightness[mask] - .5, target[mask]], dtype=float)


def model(weights, data):
    return (data[2] + .5) * expit(np.einsum("i,ij->j", weights, data[:5]))


def report(label, prediction, target):
    delta = prediction - target
    common = np.sum((prediction >= .5) & (target >= .5))
    union = np.sum((prediction >= .5) | (target >= .5))
    print(f"{label:16} {prediction.mean():.4f} {target.mean():.4f} "
          f"{abs(delta).mean():.4f} {np.sqrt(np.mean(delta**2)):.4f} {common/union:.4f}")


def main():
    if "--fetch" in sys.argv:
        fetch()
    for key, expected in hashes.items():
        with path(*key).open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
                raise ValueError(f"{path(*key)} differs from the checked source")
    if "--fetch" in sys.argv:
        return
    labels = tifffile.imread(path("", "SCL"))
    fjord, olden = [window(labels, *args) for args in sources]
    pooled = np.concatenate((fjord[:, ::2], olden[:, ::4]), axis=1)
    print("Training site    model  target   MAE    RMS   IoU")
    for data in (fjord, olden):
        report("June unchanged", data[2] + .5, data[-1])
    for name, train in (("Fjord", fjord), ("Olden", olden), ("Both", pooled)):
        a = train[:, ::7]
        fit = least_squares(lambda w: model(w, a) - a[-1], np.zeros(5), max_nfev=12)
        print(name, fit.x.round(4))
        for test in (fjord, olden):
            report(name, model(fit.x, test), test[-1])
    for test in (fjord, olden):
        report("Rounded", model([-1.72, 1.06, 4.71, -4.08, 4.68], test), test[-1])


if __name__ == "__main__":
    main()
