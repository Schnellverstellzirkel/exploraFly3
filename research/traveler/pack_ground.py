"""Compile a nested elevation grid, grade and de-lit material fields for the terrain."""

import argparse
import struct
import subprocess
from pathlib import Path

import corridor
import ground_cover
import numpy as np
import tifffile
from kerdata import across, along, sample, start
from returns import SOUTH, WEST, N
from runway import elevation as runway_elevation
from scipy import ndimage

MAGIC = b"EFKERR02"
NEAR_N = 1856
FAR_N = 1024
AIR_N = 2048
AIR_LEVELS = 12

NEAR_BOUNDS = (-2321.25, 2318.75, -1296.25, 3343.75, -64.0, 192.0)
FAR_BOUNDS = (-20480.0, 20480.0, -6000.0, 34960.0, -192.0, 320.0)
AIR_BOUNDS = (WEST, WEST + N, SOUTH, SOUTH + N)


def sample_filtered(tile: Path, x: np.ndarray, y: np.ndarray, sigma: float = 0.0):
    """Sample GeoTIFF in runway coordinates with optional Gaussian prefilter."""
    f = tifffile.TiffFile(tile)
    tags = f.pages[0].geotiff_tags
    offset = np.array(tags["ModelTiepoint"][-3:-1], dtype=np.float64)
    pixel = np.array(tags["ModelPixelScale"][:2], dtype=np.float64) * np.array([1.0, -1.0])
    a = f.asarray().astype(np.float32)
    if sigma > 0.0:
        if a.ndim == 2:
            a = ndimage.gaussian_filter(a, sigma=sigma, mode="nearest")
        else:
            a = np.stack(
                [
                    ndimage.gaussian_filter(a[..., c], sigma=sigma, mode="nearest")
                    for c in range(a.shape[-1])
                ],
                axis=-1,
            )
    xy = (start + x[..., None] * across + y[..., None] * along - offset) / pixel - 0.5
    i, j = xy[..., 1], xy[..., 0]
    if a.ndim == 2:
        return ndimage.map_coordinates(a, (i, j), order=1, mode="constant", cval=np.nan)
    h, w = a.shape[:2]
    valid = (i >= 0.0) & (i <= h - 1.0) & (j >= 0.0) & (j <= w - 1.0)
    out = np.stack(
        [
            ndimage.map_coordinates(a[..., c], (i, j), order=1, mode="constant", cval=0.0)
            for c in range(a.shape[-1])
        ],
        axis=-1,
    )
    return out, valid


def grid_xy(n: int, bounds):
    xmin, xmax, ymin, ymax = bounds[:4]
    xs = xmin + (np.arange(n, dtype=np.float64) + 0.5) * ((xmax - xmin) / n)
    ys = ymin + (np.arange(n, dtype=np.float64) + 0.5) * ((ymax - ymin) / n)
    return np.meshgrid(xs, ys)


def fill_nans(arr: np.ndarray, smooth_exterior: float = 0.0) -> np.ndarray:
    invalid = ~np.isfinite(arr)
    if not np.any(invalid):
        return arr
    dist, idx = ndimage.distance_transform_edt(invalid, return_indices=True)
    filled = arr[tuple(idx)]
    if smooth_exterior > 0.0:
        blurred = ndimage.gaussian_filter(filled, sigma=smooth_exterior, mode="nearest")
        w = smoothstep(0.0, 28.0, dist)
        filled = filled * (1.0 - w) + blurred * w
    return filled


def quantize_dem(z: np.ndarray, zmin: float, zmax: float) -> np.ndarray:
    q = (z - zmin) / (zmax - zmin)
    return np.clip(np.rint(q * 65535.0), 0, 65535).astype("<u2")


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def build_near_dem(match: Path, z0: float, cache: Path, roads) -> np.ndarray:
    X, Y = grid_xy(NEAR_N, NEAR_BOUNDS)
    # Bring the USGS elevation layers onto the same 2.5 m sample lattice as the mesh.
    z_hi = sample_filtered(match / "kerz.tif", X, Y, sigma=0.75) - z0
    z_lo = sample_filtered(match / "kervalley.tif", X, Y, sigma=0.0) - z0
    z = np.where(np.isfinite(z_hi), z_hi, z_lo)
    z = fill_nans(z)
    # Normalize through survey gaps before interpolation so a missing
    # ground return under a crown cannot pull grade down towards zero.
    ground = np.load(cache / "ground.npy", mmap_mode="r")
    ok = np.isfinite(ground)
    local = ndimage.gaussian_filter(np.where(ok, ground, 0.0), 0.87)
    support = ndimage.gaussian_filter(ok.astype(np.float32), 0.87)
    pos = (Y - SOUTH - 0.5, X - WEST - 0.5)
    valid = ndimage.map_coordinates(support, pos, order=1)
    measured = ndimage.map_coordinates(local, pos, order=1) / np.maximum(0.001, valid)
    border = np.minimum(np.minimum(X - WEST, WEST + N - X), np.minimum(Y - SOUTH, SOUTH + N - Y))
    quality = smoothstep(0.15, 0.80, valid) * smoothstep(0.0, 35.0, border)
    z = z * (1.0 - quality) + measured * quality
    decks = corridor.spans(roads, np.load(cache / "decks.npy"))
    z = corridor.grade(z, roads, X[0, 0], Y[0, 0], X[0, 1] - X[0, 0], decks)

    # Blend smoothly onto the surveyed runway 12 longitudinal profile so rollout stays clean.
    wx = 1.0 - smoothstep(16.0, 34.0, np.abs(X))
    wy = smoothstep(-25.0, 5.0, Y) * (1.0 - smoothstep(1825.0, 1875.0, Y))
    w_rwy = wx * wy
    z_rwy = runway_elevation(np.clip(Y, 0.0, 1830.0))
    z = z * (1.0 - w_rwy) + z_rwy * w_rwy

    print(
        f"nearDem: z=[{z.min():.2f}, {z.max():.2f}] m (quant [{NEAR_BOUNDS[4]}, {NEAR_BOUNDS[5]}])"
    )
    return quantize_dem(z, NEAR_BOUNDS[4], NEAR_BOUNDS[5])


def build_far_dem(match: Path, z0: float) -> np.ndarray:
    X, Y = grid_xy(FAR_N, FAR_BOUNDS)
    # 10 m -> 40 m/px needs sigma~1.8; 40 m far tile fills up to 35 km downrange.
    z_mid = sample_filtered(match / "kervalley.tif", X, Y, sigma=1.8) - z0
    z_far = sample_filtered(match / "kerfar.tif", X, Y, sigma=0.0) - z0
    z = np.where(np.isfinite(z_mid), z_mid, z_far)
    missing = int(np.sum(~np.isfinite(z)))
    z = fill_nans(z, smooth_exterior=22.0)
    print(f"farDem:  z=[{z.min():.2f}, {z.max():.2f}] m, filled={missing}/{z.size} px")
    return quantize_dem(z, FAR_BOUNDS[4], FAR_BOUNDS[5])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("match", type=Path)
    parser.add_argument("cache", type=Path)
    parser.add_argument("assets", type=Path)
    args = parser.parse_args()
    match = args.match
    out_path = args.assets / "kerrville.ground.zst"
    z0 = float(sample(match / "kerz.tif", np.array([0.0]), np.array([0.0]))[0])
    roads = corridor.read(args.cache)
    near_u16 = build_near_dem(match, z0, args.cache, roads)
    far_u16 = build_far_dem(match, z0)
    materials = np.load(args.cache / "materials.npy")
    if materials.shape != (AIR_N, AIR_N, 4) or not np.isfinite(materials).all():
        raise ValueError("Invalid surface data")
    air_u8 = ground_cover.encode(materials)
    decks = corridor.spans(roads, np.load(args.cache / "decks.npy"))
    corridor.pack(roads, decks, args.assets / "kerrville.roads.zst")
    header = struct.pack(
        "<8sIIII6f6f4f2f",
        MAGIC,
        NEAR_N,
        FAR_N,
        AIR_N,
        AIR_LEVELS,
        *NEAR_BOUNDS,
        *FAR_BOUNDS,
        *AIR_BOUNDS,
        z0,
        0.0,
    )
    assert len(header) == 96, len(header)

    def elevation_bytes(grid):
        return np.diff(grid, axis=0, prepend=np.zeros_like(grid[:1])).astype("<u2").tobytes()

    raw = header + elevation_bytes(near_u16) + elevation_bytes(far_u16) + air_u8
    print(f"Raw payload: {len(raw):,} bytes")

    proc = subprocess.run(
        ["zstd", "-14", "-f", "--check", "-o", str(out_path)],
        input=raw,
        check=True,
    )
    assert proc.returncode == 0
    print(f"Wrote {out_path} ({out_path.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
