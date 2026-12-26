"""Build bounded 2.5 m residuals on top of the playable Norwegian surveys.

Run from the root after the road-input step. See README for attribution.
Requires numpy, scipy, tifffile, imagecodecs and the zstd CLI.
"""

import argparse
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


def read(name, west, south, offset):
    path = root / (name + ".tif")
    if not path.exists():
        a, b = west - 1.25, south - 1.25
        query = [
            f"bbox={a},{b},{a + 4000},{b + 4000}",
            "bboxSR=25832",
            "size=1600,1600",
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
            if tif.pages[0].shape != (1600, 1600):
                raise ValueError(f"{name}: bad raster dimensions")
        tmp.replace(path)
    with tifffile.TiffFile(path) as tif:
        geo = tif.geotiff_metadata
        if geo["ModelTiepoint"][3:5] != [west - 1.25, south + 3998.75] or geo[
            "ModelPixelScale"
        ][:2] != [2.5, 2.5]:
            raise ValueError(f"{name}: registration changed")
        h = tif.asarray()[::-1] - offset
    if not np.all(np.isfinite(h)) or h.min() < -500 or h.max() > 3500:
        raise ValueError(f"{name}: invalid survey height")
    return h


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
    t = np.minimum(1.0, np.maximum(0.0, (ndi.distance_transform_edt(active) - 1) / 28))
    w = np.round(15 * t * t * (3 - 2 * t)).astype(np.uint16)
    q = np.where(w > 0, q, 0)
    data = ((q.astype(np.int16).view(np.uint16) << 4) | w).astype("<u2")
    # Coarse vertices retain a fractional blend but no elevation edit.
    assert np.all(data[::4, ::4] < 16)
    keep = (w == 15) & ((xx != x) | (yy != y))

    def stats(error):
        a = error[keep]
        return f"RMS {np.sqrt(np.mean(a * a)):.2f} m p95 {np.percentile(np.abs(a), 95):.2f} m"

    print(
        f"{keep.sum():8} fine samples   {stats(h - plane)} -> {stats(h - plane - q / 128)}"
    )
    return data


def build(region, output):
    west, south, offset, boxes = sites[region]
    source = Path(".cache/lanes") / (region + ".base")
    heights = np.memmap(source, mode="r", dtype="<u2", shape=(4096, 4096))
    lakes = np.memmap(
        source, mode="r", dtype="u1", shape=(4096, 4096), offset=4096**2 * 2
    )
    roads = np.frombuffer(
        subprocess.check_output(["zstd", "-qdc", f"assets/{region}.grade.zst"]),
        dtype=page,
    )
    taken = np.zeros((1024, 1024), bool)
    taken.flat[roads["key"]] = True
    guard = ndi.maximum_filter(taken, size=3)
    records = []
    for name, x, y in boxes:
        print(name, end="  ")
        h = read(name, west + x, south + y, offset)
        i, j = 2048 + x // 10, 2048 + y // 10
        # Round inward onto 40 m boundaries, leaving room for the last
        # bilinear support point. Keep the high-resolution sample outside
        # the page region as the last corner when computing residuals.
        u, v = (-i) % 4, (-j) % 4
        i += u
        j += v
        nx, ny = (399 - u) // 4, (399 - v) // 4
        h = h[4 * v : 4 * v + 16 * ny + 1, 4 * u : 4 * u + 16 * nx + 1]
        rect = np.s_[j : j + ny * 4 + 1, i : i + nx * 4 + 1]
        base = heights[rect].astype(np.float32) / 16 - 128
        valid = (base > 35) & (ndi.maximum_filter(lakes[rect], size=7) == 0)
        valid &= np.abs(base - h[::4, ::4]) < 8
        good = valid[:-1, :-1].repeat(4, 0).repeat(4, 1)
        good &= ~guard[j // 4 : j // 4 + ny, i // 4 : i // 4 + nx].repeat(16, 0).repeat(
            16, 1
        )
        good[[0, -1], :] = False
        good[:, [0, -1]] = False
        data = encode(base, h, good)
        blocks = data.reshape(ny, 16, nx, 16).transpose(0, 2, 1, 3)
        rows, cols = np.nonzero(blocks.any(axis=(2, 3)))
        out = np.empty(len(rows), page)
        out["key"] = (j // 4 + rows) * 1024 + i // 4 + cols
        out["data"] = blocks[rows, cols]
        records.append(out)
    result = np.concatenate(records)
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
