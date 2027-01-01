"""Build bounded 2.5 m residuals on top of the playable Norwegian surveys.

Run from the root after the road-input step and make build/coast. See README for attribution.
Requires numpy, scipy, tifffile, imagecodecs and the zstd CLI.
"""

import argparse
import os
import subprocess
from pathlib import Path

import numpy as np
import tifffile
from scipy import ndimage as ndi

root = Path(".cache/relief/rock")
service = "https://hoydedata.no/arcgis/rest/services/DTM/ImageServer/exportImage"
sites = {
    "olden": (
        379200,
        6845000,
        34.05,
        [
            ("oldwest", 400, 1200),
            ("oldcap", 5200, -600),
            ("oldice", 1600, -8500),
            ("steep", 4600, 4100),
            ("pass", 3200, 3840),
            ("nord", 4400, 7600, 4000, 4640),
            ("westbank", -4640, 13320, 1280, 1280),
        ],
    ),
    "fjord": (
        397000,
        6879200,
        2.5,
        [("vatn", -8600, -7000), ("rime", 9400, 600), ("geir", -4000, 6600)],
    ),
}
page = np.dtype([("key", "<u4"), ("data", "<u2", (16, 16))])


def read(name, west, south, offset, width=4000, height=4000, pitch=2.5):
    nx, ny = int(width / pitch), int(height / pitch)
    if nx * pitch != width or ny * pitch != height:
        raise ValueError("Nonintegral raster size")
    path = root / (name + ".tif")
    if not path.exists():
        a, b = west - pitch / 2, south - pitch / 2
        query = [
            f"bbox={a},{b},{a + width},{b + height}",
            "bboxSR=25832",
            f"size={nx},{ny}",
            "imageSR=25832",
            'renderingRule={"rasterFunction":"None"}',
            "interpolation=RSP_BilinearInterpolation",
            "format=tiff",
            "pixelType=F32",
            "compression=LZ77",
            "f=image",
        ]
        tmp = path.with_suffix(".part")
        subprocess.run(
            [
                "curl",
                "-fsSL",
                "--retry",
                "2",
                "--max-time",
                "120",
                "-G",
                service,
                *[u for q in query for u in ("--data-urlencode", q)],
                "-o",
                tmp,
            ],
            check=True,
        )
        with tifffile.TiffFile(tmp) as tif:
            if tif.pages[0].shape != (ny, nx):
                raise ValueError(f"{name}: bad raster dimensions")
        tmp.replace(path)
    with tifffile.TiffFile(path) as tif:
        geo = tif.geotiff_metadata
        tie = [west - pitch / 2, south + height - pitch / 2]
        if (
            tif.pages[0].shape != (ny, nx)
            or geo["ModelTiepoint"][3:5] != tie
            or geo["ModelPixelScale"][:2] != [pitch, pitch]
        ):
            raise ValueError(f"{name}: registration changed")
        h = tif.asarray()[::-1] - offset
    if not np.all(np.isfinite(h)) or h.min() < -500 or h.max() > 3500:
        raise ValueError(f"{name}: invalid survey height")
    return h


def coast(h, x, y, pitch):
    """Match the island warp before extracting the fine-scale residual."""
    ny, nx = h.shape
    command = [
        Path(os.getenv("BUILD", "build")) / "coast",
        "--window",
        *map(str, [x, y, pitch, nx, ny]),
    ]
    adjusted = subprocess.check_output(command, input=h.astype("=f4", copy=False).tobytes())
    return np.frombuffer(adjusted, dtype="=f4").reshape(h.shape)


def encode(base, h, active):
    # The subcell correction is zero at 10 m control points. Removing the
    # low band from this survey also removes the difference between exports.
    yy, xx = np.indices(active.shape, dtype=np.float32) * 0.25

    def linear(z):
        return ndi.map_coordinates(z, [yy, xx], order=1, mode="nearest")

    ref = h[::4, ::4]
    plane = linear(base)
    h = h[:-1, :-1]
    delta = h - linear(ref)
    # Detect service holes even inside a nominally valid raster. Some
    # interpolated returns at Vatn are 850 m below all four supports.
    # Disable the affected neighbourhood before computing the blend.
    active &= np.abs(delta) < 160.0
    # A vertex on an edge must fit in both adjacent cells. Its two endpoints
    # give a sufficient bound regardless of the other four heights.
    x = xx.astype(int)
    y = yy.astype(int)
    x1 = np.ceil(xx).astype(int)
    y1 = np.ceil(yy).astype(int)
    support = [base[j, i] for i in [x, x1] for j in [y, y1]]
    lo = np.minimum.reduce(support)
    hi = np.maximum.reduce(support)
    # Reserve 1/128 m precision for the clamps. Quantizing the interior at
    # 1/32 m keeps the compressed size low relative to survey noise.
    q = np.round(32 * delta) * 4
    q = np.clip(
        q,
        np.maximum(-2048, np.ceil(128 * (lo - plane))),
        np.minimum(2047, np.floor(128 * (hi - plane))),
    )
    # One shared, smooth confidence field on the 2.5 m vertices. Fade
    # effects into the procedural surface across dry/wet or unsurveyed ground.
    t = np.minimum(1.0, np.maximum(0.0, (ndi.distance_transform_edt(active) - 1) / 10))
    w = np.round(15 * t * t * (3 - 2 * t)).astype(np.uint16)
    q = np.where(w > 0, q, 0)
    data = ((q.astype(np.int16).view(np.uint16) << 4) | w).astype("<u2")
    # Coarse vertices retain a fractional blend but no elevation edit.
    assert np.all(data[::4, ::4] < 16)
    return data


def windows(boxes, west, south, offset):
    """Stitch the overlapping exports before testing support.

    A chunk owns its west/south vertices. Its halo includes 80 m of
    neighbours for DEM interpolation and the confidence transform. All
    indices are integer multiples of the 10 m terrain anchor spacing.
    """
    sources = []
    work = set()
    size, halo = 128, 8
    for name, x, y, *dimensions in boxes:
        assert x % 10 == 0 and y % 10 == 0
        h = coast(read(name, west + x, south + y, offset, *dimensions), x, y, 2.5)
        i, j = 2048 + x // 10, 2048 + y // 10
        sources.append((i, j, h))
        for a in range(i // size, (i + (h.shape[1] - 1) // 4) // size + 1):
            for b in range(j // size, (j + (h.shape[0] - 1) // 4) // size + 1):
                work.add((a * size, b * size))

    for i, j in sorted(work):
        x0, y0 = i - halo, j - halo
        n = 4 * (size + 2 * halo) + 1
        data = np.full((n, n), np.nan, dtype=np.float32)
        for x, y, h in sources:
            u, v = 4 * (x - x0), 4 * (y - y0)
            a, b = max(0, u), max(0, v)
            c, d = min(n, u + h.shape[1]), min(n, v + h.shape[0])
            if a < c and b < d:
                data[b:d, a:c] = h[b - v : d - v, a - u : c - u]
        yield i, j, size, halo, data


def corrections(heights, blocked, roads, windows):
    for i, j, size, halo, h in windows:
        x0, y0 = i - halo, j - halo
        x1, y1 = i + size + halo, j + size + halo
        if min(x0, y0) < 0 or max(x1, y1) >= 4096:
            raise ValueError("Survey lies outside the terrain")
        rect = np.s_[y0 : y1 + 1, x0 : x1 + 1]
        base = heights[rect].astype(np.float32) / 16 - 128
        # Reject the *whole* 10 m cell if even one support is in the
        # water or lacks a matching datum. The old fixed 35 m floor
        # discarded real benches on the landward side of the shoreline.
        valid = (base > 1.5) & ~blocked[rect] & (np.abs(base - h[::4, ::4]) < 8)
        supported = valid[1:, 1:] & valid[1:, :-1] & valid[:-1, 1:] & valid[:-1, :-1]
        road = roads[y0 // 4 : y1 // 4, x0 // 4 : x1 // 4]
        active = supported.repeat(4, 0).repeat(4, 1) & ~road.repeat(16, 0).repeat(16, 1)
        active &= np.isfinite(h[:-1, :-1])
        active[[0, -1], :] = False
        active[:, [0, -1]] = False
        s = np.s_[4 * halo : -4 * halo, 4 * halo : -4 * halo]
        if not active[s].any():
            continue
        data = encode(base, np.nan_to_num(h), active)[s]
        blocks = data.reshape(size // 4, 16, size // 4, 16).transpose(0, 2, 1, 3)
        rows, cols = np.nonzero(blocks.any(axis=(2, 3)))
        out = np.empty(len(rows), page)
        out["key"] = (j // 4 + rows) * 1024 + i // 4 + cols
        out["data"] = blocks[rows, cols]
        yield out


def build(region, output):
    west, south, offset, boxes = sites[region]
    source = Path(".cache/lanes") / (region + ".base")
    heights = np.memmap(source, mode="r", dtype="<u2", shape=(4096, 4096))
    lakes = np.memmap(source, mode="r", dtype="u1", shape=(4096, 4096), offset=4096**2 * 2)
    roads = np.frombuffer(
        subprocess.check_output(["zstd", "-qdc", f"assets/{region}.grade.zst"]),
        dtype=page,
    )
    taken = np.zeros((1024, 1024), bool)
    taken.flat[roads["key"]] = True
    # A road address designates a whole patch, but a moved elevation
    # anchor can support the last 10 m of its neighbour as well.
    blocked = lakes != 0
    xx = (roads["key"] % 1024) * 4
    yy = (roads["key"] // 1024) * 4
    for j in range(4):
        for i in range(4):
            blocked[yy + j, xx + i] |= roads["data"][:, 4 * j, 4 * i] != 0
    records = corrections(heights, blocked, taken, windows(boxes, west, south, offset))
    result = np.concatenate(list(records))
    result.sort(order="key")
    if (
        len(roads) + len(result) > 65535
        or np.any(taken.flat[result["key"]])
        or not np.all(result["key"][1:] > result["key"][:-1])
    ):
        raise ValueError("Overlapping or excess pages")
    packed = subprocess.check_output(
        ["zstd", "-q", "-T1", "-12", f"--stream-size={result.nbytes}", "-c"],
        input=result.tobytes(),
    )
    print(region, len(result), "pages,", round(len(packed) / 2**20, 2), "MiB")
    (output / (region + ".crag.zst")).write_bytes(packed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=root)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    root.mkdir(exist_ok=True, parents=True)
    for region in sites:
        build(region, args.out)
