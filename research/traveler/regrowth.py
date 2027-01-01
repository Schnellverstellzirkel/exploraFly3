"""Insert independently observed regrowth into an existing Kerrville survey.

Use the 2018-based stand as input. For source dates, attribution, model
limitations and the exact reconstruction command, see regrowth.md.
"""

import argparse
import struct
import subprocess
from pathlib import Path

import numpy as np
import tifffile
from corridor import closest
from ground_cover import sky_fraction
from kerdata import across, along, start
from returns import SOUTH, WEST
from scipy import ndimage as nd
from stand import envelope, fit, refine, write_crowns

X0, Y0 = -220, -414
NX, NY = 440, 292
offset = np.array([Y0 - SOUTH, X0 - WEST])


def raster(path, shift=0.0):
    """Read only the intersecting tiles of the 0.6 m UTM image."""
    with tifffile.TiffFile(path) as source:
        page = source.pages[0]
        tags = page.geotiff_tags
        e0, n0 = tags["ModelTiepoint"][-3:-1]
        de, dn = tags["ModelPixelScale"][:2]
        if (
            tags["ProjectedCSTypeGeoKey"] != 26914
            or not page.is_tiled
            or not np.allclose([de, dn], 0.6)
        ):
            raise ValueError("Expected a tiled NAD83 / UTM 14N image")
        y, x = np.ogrid[:NY, :NX]
        x, y = x + X0 + 0.5, y + Y0 + 0.5 - shift
        u = (start[0] - e0 + x * across[0] + y * along[0]) / de - 0.5
        v = (n0 - start[1] - x * across[1] - y * along[1]) / dn - 0.5
        w, h = page.tilewidth, page.tilelength
        nx = (page.imagewidth + w - 1) // w
        a, b = int(u.min()) // w, int(v.min()) // h
        n = int(u.max() + 1) // w - a + 1
        m = int(v.max() + 1) // h - b + 1
        if (
            u.min() < 0
            or v.min() < 0
            or u.max() >= page.imagewidth - 1
            or v.max() >= page.imagelength - 1
        ):
            raise ValueError("Survey window is outside image")
        image = np.empty((m * h, n * w, page.samplesperpixel), page.dtype)
        for j in range(m):
            for i in range(n):
                index = (b + j) * nx + a + i
                source.filehandle.seek(page.dataoffsets[index])
                tile = page.decode(
                    source.filehandle.read(page.databytecounts[index]), index
                )[0]
                image[j * h : (j + 1) * h, i * w : (i + 1) * w] = tile[0]
        if image.shape[2] == 1 and np.any(image == 65535):
            raise ValueError("Incomplete height coverage")
        return np.stack(
            [
                nd.map_coordinates(ch, (v - b * h, u - a * w), order=1, output=float)
                for ch in np.moveaxis(image, -1, 0)
            ]
        )


def unpack(path):
    return subprocess.check_output(["zstd", "-qdc", path])


def trees(path):
    data = unpack(path)
    magic, count, west, south, n = struct.unpack_from("<8sIiiI", data)
    if (magic, west, south, n) != (b"EFSTAND1", WEST, SOUTH, 4096):
        raise ValueError("bad stand")
    return np.frombuffer(data, dtype="<u2", offset=24).reshape(count, 4)[
        :, [1, 0, 2, 3]
    ] / [16, 16, 256, 256]


def streets(path):
    data = unpack(path)
    magic, n, decks = struct.unpack_from("<8sII", data)
    if magic != b"EFROAD01":
        raise ValueError("bad roads")
    k = 16 + 36 * decks
    paths = []
    for _ in range(n):
        size, _kind = struct.unpack_from("<II", data, k)
        paths.append(
            np.frombuffer(data, dtype="<f4", count=3 * size, offset=k + 8)
            .reshape(-1, 3)
            .astype(float)
        )
        k += 8 + size * 12
    return paths


def roofs(path):
    data = unpack(path)
    magic, n, _fences = struct.unpack_from("<8sII", data)
    if magic != b"EFSITE02":
        raise ValueError("bad site")
    return np.frombuffer(data, dtype="<f4", count=9 * n, offset=16).reshape(-1, 9)


def local(stems):
    coords = stems.copy()
    coords[:, :2] -= offset
    keep = ((coords[:, :2] >= -25) & (coords[:, :2] < [NY + 25, NX + 25])).all(1)
    return coords[keep]


def recover(stems, naip, models):
    # Compare locally supported upper envelopes in metres, with a one-texel
    # registration adjustment for the first two surveys. Growth must be
    # woody in two recent surveys and have a live-leaf signature.
    old = envelope(local(stems), (NY, NX))
    r, g, _b, ir = raster(naip)
    index = (ir - r) / (ir + r + 1)
    foliage = (index > 0.145) & (ir > 65) & (g > 0.91 * r) & (r < 137)
    a, c, d = [raster(p, s)[0] * 0.01 for p, s in zip(models, [-0.6, -0.6, 0.0])]
    older = nd.maximum_filter(np.maximum(a, old), 3)
    current = np.minimum(1.24 * d, nd.maximum_filter(1.11 * c, 3) + 1.2)
    growth = (
        (current > older + 1.0) & (older < 3.6) & (current > 2.0) & (c > 1.3) & foliage
    )
    observed = np.where(growth, current, 0.0)
    found = refine(observed, fit(observed))
    found = found[(found[:, 2] > 2.5) & (found[:, 3] > 1.1)]
    found[:, :2] += offset
    return found


def protect(found, paths, walls):
    # Test the quantised output footprint, with clearance for leaning tips.
    units = np.array([16.0, 16.0, 256.0, 256.0])
    found = np.rint(found * units) / units
    xy = found[:, [1, 0]] + [WEST, SOUTH]
    dist = closest(xy, paths, 30.0)
    for x, y, a, b, theta, *_ in walls:
        c, s = np.cos(theta), np.sin(theta)
        rot = (xy - [x, y]) @ np.array([[c, -s], [s, c]])
        extent = np.abs(rot) - [0.5 * a, 0.5 * b]
        dist = np.minimum(dist, np.linalg.norm(np.maximum(0, extent), axis=1))
    return found[dist > 0.60 + 1.50 * found[:, 3]]


def update_exposure(raw, before, after, window):
    """Integrate the change in visible sky from surveyed crowns and buildings."""
    magic, side, far, n, levels, w, e, s, north, z0, z1, *rest = struct.unpack_from(
        "<8sIIII6f6f4f2f", raw
    )
    if (magic, side, far, n, levels) != (b"EFKERR02", 1856, 1024, 2048, 12) or rest[
        6:10
    ] != [WEST, WEST + 4096, SOUTH, SOUTH + 4096]:
        raise ValueError("Unexpected terrain grid")
    if len(raw) != 96 + 2 * (side**2 + far**2) + 4 * n**2:
        raise ValueError("Invalid terrain size")

    # A local 1 m lattice, aligned to the 2 m exposure grid. The outer
    # margin exceeds the longest horizon ray plus crown and filter support.
    xmin, ymin, size = window
    relative = np.array([ymin - SOUTH, xmin - WEST])
    y, x = np.mgrid[:size, :size]
    rows = (ymin + y + 0.5 - s) * side / (north - s) - 0.5
    cols = (xmin + x + 0.5 - w) * side / (e - w) - 0.5
    grid = np.frombuffer(raw, "<u2", offset=96, count=side**2).reshape(side, side)
    field = grid.cumsum(axis=0, dtype=np.uint16)
    ground = nd.map_coordinates(field, (rows, cols), output=np.float32, order=1)
    ground = ground * ((z1 - z0) / 65535.0) + z0

    def aperture(stems, walls):
        buildings = walls.copy()
        buildings[:, :2] -= relative[::-1]
        local = stems.copy()
        local[:, :2] -= relative
        inside = ((local[:, :2] >= -25) & (local[:, :2] < size + 25)).all(axis=1)
        high = envelope(local[inside], ground.shape)
        return sky_fraction(ground, high, buildings)

    loss = aperture(*before) - aperture(*after)
    delta = np.rint(loss * 255.0).astype(np.int16)

    # Discard any near-field DEM reconstruction bias shared by the two
    # aperture estimates. The other three material channels remain intact.
    encoded = np.frombuffer(raw, dtype="u1", offset=len(raw) - n * n).reshape(n, n)
    sky = encoded.cumsum(axis=0, dtype=np.uint8)
    i, j = relative // 2
    region = sky[i : i + size // 2, j : j + size // 2]
    region[:] = np.clip(region - delta, 0, 255)
    encoded = np.diff(sky, axis=0, prepend=np.zeros_like(sky[:1]))
    return raw[: -n * n] + encoded.tobytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "source",
        type=Path,
        help="Directory containing the unmodified stand, props, roads and terrain",
    )
    parser.add_argument("out", type=Path, help="Separate destination directory")
    parser.add_argument(
        "naip", type=Path, help="NAIP four-band survey of 20 August 2024"
    )
    parser.add_argument(
        "chm", type=Path, nargs=3, help="NTSG 2018, 2022 and 2024 canopy height models"
    )
    args = parser.parse_args()
    if args.source.resolve() == args.out.resolve():
        parser.error(
            "Use a separate destination directory to retain the original survey"
        )
    stand = "kerrville.stand.zst"
    terrain = "kerrville.ground.zst"
    previous = trees(args.source / stand)
    roads = streets(args.source / "kerrville.roads.zst")
    buildings = roofs(args.source / "kerrville.props.zst")
    found = recover(previous, args.naip, args.chm)
    added = protect(found, roads, buildings)
    print(
        f"Recovered {len(found)} candidate crowns, keeping {len(added)} with clearance"
    )
    if len(added) == 0:
        raise ValueError("No compatible crowns")
    updated = np.vstack([previous, added])
    ground = update_exposure(
        unpack(args.source / terrain), (previous, buildings), (updated, buildings), (-400, -700, 800)
    )
    args.out.mkdir(parents=True, exist_ok=True)
    write_crowns(args.out / stand, updated)
    subprocess.run(
        ["zstd", "-q", "-14", "--check", "-f", "-o", str(args.out / terrain)],
        input=ground,
        check=True,
    )


if __name__ == "__main__":
    main()
