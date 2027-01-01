"""Refit conditional June snow retention, then test on separate 10.24 km windows.

From the game root run python3 research/uplands/survival.py --fetch once.
Re-run without --fetch to use the cached COG intervals. Requires curl, zstd,
NumPy, SciPy and tifffile. Contains modified Copernicus Sentinel data (2018).
"""

import argparse
import hashlib
from pathlib import Path
import subprocess

import numpy as np
from scipy.optimize import least_squares
from scipy.special import expit
import tifffile


CACHE = Path(".cache/uplands/sentinel")
URL = "https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/32/V"
DIGEST = "4d80649bacff323767945bc6d95b08e9e76865abb731b698003593a60aa289ed"
# Survey centre in EPSG 32632 and containing Sentinel grid.
SITES = {"fjord": (397000, 6879200, "LP"), "olden": (379200, 6845000, "LP"),
         "tafjord": (420440, 6895000, "MP")}
# Each tuple gives the region, 10 m tile row and column in its Sentinel grid.
TRAIN = [("fjord", 2, 8), ("olden", 5, 8)]
DEVELOPMENT = [("fjord", 3, 8), ("fjord", 1, 8), ("olden", 4, 8)]
TEST = [("fjord", 2, 9), ("olden", 5, 7), ("olden", 4, 7), ("fjord", 1, 9)]
TRANSFER = [("tafjord", 1, 2)]


def band(grid, name, row, col, fetch):
    scene = f"S2B_32V{grid}_20180701_1_L2A"
    url = f"{URL}/{grid}/2018/7/{scene}/{name}.tif"

    def part(key, offset, length):
        path = CACHE / f"{scene}_{name}_{key}"
        if not path.exists() and fetch:
            data = subprocess.check_output([
                "curl", "-fsSL", "--retry", "2", "--max-time", "45",
                "--max-filesize", str(length), "--range", f"{offset}-{offset+length-1}", url
            ])
            if len(data) != length:
                raise ValueError(f"Bad range from {url}")
            path.write_bytes(data)
        return path

    with tifffile.TiffFile(part("header", 0, 32768)) as tif:
        p = tif.pages[0]
        west = 300000 if grid == "LP" else 399960
        pitch = 10 if name == "B03" else 20
        if (list(p.tags[33922].value[3:5]) != [west, 6900000]
                or p.shape != (109800 // pitch,) * 2 or p.tilewidth != p.tilelength):
            raise ValueError(f"Unexpected registration of {name} in {scene}")
        size = 10240 // pitch
        j, y = divmod(row * size, p.tilelength)
        i, x = divmod(col * size, p.tilewidth)
        k = j * ((p.shape[1] + p.tilewidth - 1) // p.tilewidth) + i
        data = part(k, p.dataoffsets[k], p.databytecounts[k]).read_bytes()
        decoded = p.decode(data, k)[0].reshape(p.tilelength, p.tilewidth)
        return decoded[y:y+size, x:x+size]


def relief(region):
    # EFH1 has two planes of zigzag bytes and 16-bit modular prefix sums.
    payload = Path(f"assets/{region}.efh").read_bytes()
    if payload[:4] != b"EFH1":
        raise ValueError("Unexpected terrain format")
    raw = subprocess.check_output(["zstd", "-qcd"], input=payload[4:])
    lo, hi = np.frombuffer(raw, np.uint8).reshape(2, 4096, 4096)
    v = lo + (hi.astype(np.uint16) << 8)
    d = (v >> 1) ^ -(v & 1)
    return d.cumsum(axis=0, dtype=np.uint16).cumsum(axis=1, dtype=np.uint16)


def window(region, row, col, fetch, digest):
    cx, cy, grid = SITES[region]
    west = 300000 if grid == "LP" else 399960
    x = 2048 + col * 1024 - (cx - west) // 10
    y = 2048 + (6900000 - cy) // 10 - (row+1) * 1024
    dem = relief(region)[y:y+1025, x:x+1025].astype("f") / 16 - 128
    packed = subprocess.check_output(["zstd", "-qcd", f"assets/{region}.veg"])
    raw = np.frombuffer(packed, "<u2").reshape(4096, 4096)[y:y+1024, x:x+1024]
    june, green, bright = [((raw >> i) & 15) / 15. for i in (8, 4, 0)]

    def load(name):
        tile = band(grid, name, row, col, fetch)
        digest.update(tile.tobytes())
        data = tile[::-1].astype("f")
        return data if name == "B03" else data.repeat(2, 0).repeat(2, 1)

    # Keep the July 1 estimator and clear-pixel rules from research/geology/melt.py.
    g, swir, scl = (load(b) for b in ("B03", "B11", "SCL"))
    a, b, c, d = dem[:-1, :-1], dem[:-1, 1:], dem[1:, :-1], dem[1:, 1:]
    h = (a + b + c + d)*.25
    dx = (b + d - a - c)*.05
    dy = (c + d - a - b)*.05
    nz = 1/np.sqrt(1 + dx*dx + dy*dy)
    correction = (.776*nz + .4)/(np.maximum(0., (.776 - .12*dx + .62*dy)*nz) + .4)
    t = np.clip((g*correction - 900)/900, 0, 1)
    index = (g - swir)/np.maximum(g + swir, 1)
    target = (.5 + .5*np.tanh(2.65*index - 1.42))*t*t*(3 - 2*t)
    valid = np.isin(scl, [4, 5, 11]) & (h > 400) & (june > .02)
    if (region, row, col) == ("olden", 4, 8):
        # Diagnostic only. The fit has no site identity or position inputs.
        j, i = np.indices(h.shape)
        gully = valid & (i+x >= 2480) & (i+x < 2512) & (j+y >= 2585) & (j+y < 2648)
        print("Olden snow labels", np.sum(gully & (june >= 10/15) & (scl == 11)),
              "of", np.sum(gully & (june >= 10/15)))
        print_report("Olden gully", np.array([v[gully] for v in (h, june, green, bright, target)]))
    return np.array([v[valid] for v in (h, june, green, bright, target)])


def basis(data):
    h, june, green, bright, _ = data
    return np.array([np.ones_like(h), .001*(np.clip(h, 1000, 1600) - 1000),
                     np.maximum(june-.65, 0), -np.minimum(green, .18), bright-.5,
                     np.maximum(bright-.85, 0)])


def fit(data):
    a = basis(data)
    june, target = data[1], data[-1]

    def jacobian(w):
        p = expit(w @ a)
        return (a * (june*p*(1-p))).T

    return least_squares(lambda w: june*expit(w @ a)-target, np.ones(6), jac=jacobian,
                         bounds=([-50] + [0]*5, 50)).x


def print_report(label, data):
    h, june, green, bright, target = data
    old = june*expit(-1.72 + .00106*(np.clip(h, 650, 1600) - 1100)
                     + 4.71*(june-.5) - 4.08*green + 4.68*(bright-.5))
    new = june*expit(np.array([-.45, .48, 6.18, 11.19, 1.76, 7.89]) @ basis(data))
    print(f"{label:13} {len(h):7}", *(f"{v.mean():.4f}" for v in (june, target, old, new)),
          *(f"{np.sqrt(np.mean((v-target)**2)):.4f}" for v in (old, new)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch", action="store_true", help="Download missing COG ranges")
    args = parser.parse_args()
    if args.fetch:
        CACHE.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    print("Window          count   June   July   prev    new  RMSpr RMSnew")
    windows = TRAIN + DEVELOPMENT + TEST + TRANSFER
    samples = [window(*key, args.fetch, digest) for key in windows]
    if digest.hexdigest() != DIGEST:
        raise ValueError("Unexpected July pixels")
    weights = fit(np.hstack([samples[0][:, ::10], samples[1][:, ::20]]))
    print("Constrained fit", weights.round(5))
    for (region, row, col), sample in zip(windows, samples):
        print_report(f"{region}-{row}-{col}", sample)
    offset = len(TRAIN) + len(DEVELOPMENT)
    held = np.hstack(samples[offset:offset+len(TEST)])
    print_report("Held", held)
    print_report("Below 850", held[:, held[0] < 850])
    print_report("1350 and up", held[:, held[0] >= 1350])


if __name__ == "__main__":
    main()
