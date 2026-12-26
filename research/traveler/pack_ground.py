"""Pack Kerrville 3DEP DEMs and NAIP airfield ortho into assets/kerrville.ground.zst.

Runs in the runway 12 coordinate frame defined in kerdata.py / runway.py:
  X right, Y down runway 12, Z up relative to origin elevation z0 at (0, 0).

Requires D=/path/to/scratch containing match/{kernear,kerfield,kerz,kervalley,kerfar}.tif
and kerdata.py on PYTHONPATH (e.g. via $D/kpy).
"""

import os
import struct
import subprocess
from pathlib import Path
import numpy as np
from scipy import ndimage
import tifffile

from kerdata import start, along, across, sample
from runway import elevation as runway_elevation

MAGIC = b"EFKERR01"
NEAR_N = 1024
FAR_N = 1024
AIR_N = 1024
AIR_LEVELS = 11

NEAR_BOUNDS = (-1536.0, 1536.0, -1024.0, 2048.0, -64.0, 192.0)
FAR_BOUNDS = (-20480.0, 20480.0, -6000.0, 34960.0, -192.0, 320.0)
AIR_BOUNDS = (-1024.0, 1024.0, -768.0, 1280.0)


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
                [ndimage.gaussian_filter(a[..., c], sigma=sigma, mode="nearest") for c in range(a.shape[-1])],
                axis=-1,
            )
    xy = (start + x[..., None] * across + y[..., None] * along - offset) / pixel - 0.5
    i, j = xy[..., 1], xy[..., 0]
    if a.ndim == 2:
        return ndimage.map_coordinates(a, (i, j), order=1, mode="constant", cval=np.nan)
    h, w = a.shape[:2]
    valid = (i >= 0.0) & (i <= h - 1.0) & (j >= 0.0) & (j <= w - 1.0)
    out = np.stack(
        [ndimage.map_coordinates(a[..., c], (i, j), order=1, mode="constant", cval=0.0) for c in range(a.shape[-1])],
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


def srgb_to_linear(c: np.ndarray) -> np.ndarray:
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_u8(c: np.ndarray) -> np.ndarray:
    return np.clip(np.rint(c * 255.0), 0, 255).astype(np.uint8)


def quantize_dem(z: np.ndarray, zmin: float, zmax: float) -> np.ndarray:
    q = (z - zmin) / (zmax - zmin)
    return np.clip(np.rint(q * 65535.0), 0, 65535).astype("<u2")


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def build_near_dem(match: Path, z0: float) -> np.ndarray:
    X, Y = grid_xy(NEAR_N, NEAR_BOUNDS)
    # 2 m -> 3 m/px anti-aliased prefilter; 10 m fallback outside kerz bounds.
    z_hi = sample_filtered(match / "kerz.tif", X, Y, sigma=0.75) - z0
    z_lo = sample_filtered(match / "kervalley.tif", X, Y, sigma=0.0) - z0
    z = np.where(np.isfinite(z_hi), z_hi, z_lo)
    z = fill_nans(z)

    # Blend smoothly onto the surveyed runway 12 longitudinal profile so rollout stays clean.
    wx = 1.0 - smoothstep(16.0, 34.0, np.abs(X))
    wy = smoothstep(-25.0, 5.0, Y) * (1.0 - smoothstep(1825.0, 1875.0, Y))
    w_rwy = wx * wy
    z_rwy = runway_elevation(np.clip(Y, 0.0, 1830.0))
    z = z * (1.0 - w_rwy) + z_rwy * w_rwy

    print(f"nearDem: z=[{z.min():.2f}, {z.max():.2f}] m (quant [{NEAR_BOUNDS[4]}, {NEAR_BOUNDS[5]}])")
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


def build_airfield_mips(match: Path) -> bytes:
    X, Y = grid_xy(AIR_N, AIR_BOUNDS)

    # Compute high-res local luminance texture variance on kernear.tif (0.3 m) to isolate trees.
    near_path = match / "kernear.tif"
    nf = tifffile.TiffFile(near_path)
    na = nf.asarray().astype(np.float32) / 255.0
    nlum = 0.2126 * na[..., 0] + 0.7152 * na[..., 1] + 0.0722 * na[..., 2]
    nmean = ndimage.gaussian_filter(nlum, sigma=5.0, mode="nearest")
    nvar = np.maximum(0.0, ndimage.gaussian_filter((nlum - nmean) ** 2, sigma=6.0, mode="nearest"))
    nstd = np.sqrt(nvar)
    ntags = nf.pages[0].geotiff_tags
    noff = np.array(ntags["ModelTiepoint"][-3:-1], dtype=np.float64)
    npix = np.array(ntags["ModelPixelScale"][:2], dtype=np.float64) * np.array([1.0, -1.0])
    nxy = (start + X[..., None] * across + Y[..., None] * along - noff) / npix - 0.5
    ni, nj = nxy[..., 1], nxy[..., 0]
    nh, nw = na.shape[:2]
    nvalid = (ni >= 0.0) & (ni <= nh - 1.0) & (nj >= 0.0) & (nj <= nw - 1.0)
    near_std = ndimage.map_coordinates(nstd, (ni, nj), order=1, mode="constant", cval=0.0)

    # Prefilter both NAIP layers to match 2.0 m/texel.
    rgb_hi, ok_hi = sample_filtered(near_path, X, Y, sigma=2.2)
    rgb_lo, ok_lo = sample_filtered(match / "kerfield.tif", X, Y, sigma=0.75)
    rgb_srgb = np.where(ok_hi[..., None], rgb_hi, rgb_lo) / 255.0
    valid = ok_hi | ok_lo

    # Softly fade the atlas edges to a natural dry-green Hill Country background color.
    lin = srgb_to_linear(rgb_srgb)

    # White-balance against concrete/asphalt neutrality measured from kernear (190,189,186).
    lin[..., 0] *= 0.96
    lin[..., 1] *= 1.00
    lin[..., 2] *= 1.03

    # Seasonal calibration: NAIP is drier/tanner than the greener landing footage.
    # Shift only vegetated / earthy pixels gently toward live Texas Hill Country green
    # while leaving neutral gray runways, taxiways, roads and white hangars untouched.
    luma = 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]
    chroma_max = lin.max(axis=-1)
    chroma_min = lin.min(axis=-1)
    sat = (chroma_max - chroma_min) / np.maximum(chroma_max, 1e-4)
    veg_mask = smoothstep(0.06, 0.24, sat) * (1.0 - smoothstep(0.32, 0.58, luma))
    # Darker warm/olive spots are grass/trees; keep neutral asphalt (sat ~ 0) neutral.
    warm = smoothstep(-0.02, 0.14, (lin[..., 0] - lin[..., 2]) / np.maximum(luma, 1e-3))
    veg = veg_mask * warm
    lin[..., 0] *= 1.0 - 0.18 * veg
    lin[..., 1] *= 1.0 + 0.12 * veg
    lin[..., 2] *= 1.0 - 0.10 * veg

    # Scale overall linear reflectance to match the engine's sky/sun exposure (sceneScale = 1/12).
    # Measured f131 grass is ~[0.25, 0.31, 0.22] linear; NAIP mid grass linear is ~0.27.
    lin = np.clip(lin * 0.96, 0.0, 1.0)

    # Woodland canopy proxy (channel A): dark, green/olive-biased, textured pixels.
    # Require slight chroma and spatial variance so dark asphalt/shadows stay flat.
    luma2 = 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]
    dark = 1.0 - smoothstep(0.07, 0.21, luma2)
    fmean = ndimage.gaussian_filter(luma2, sigma=2.0, mode="nearest")
    fstd = np.sqrt(np.maximum(0.0, ndimage.gaussian_filter((luma2 - fmean) ** 2, sigma=2.5, mode="nearest")))
    tex_hi = smoothstep(0.035, 0.13, near_std)
    tex_lo = smoothstep(0.025, 0.085, fstd)
    textured = np.where(nvalid, tex_hi, tex_lo)
    greenish = smoothstep(-0.02, 0.06, lin[..., 1] - 0.5 * (lin[..., 0] + lin[..., 2]))
    not_asphalt = smoothstep(0.04, 0.14, sat)
    # Feather smoothly inward from the rotated NAIP diamond boundary AND atlas edge.
    edge_dist = ndimage.distance_transform_edt(valid)
    feather = smoothstep(0.0, 56.0, edge_dist)
    canopy = dark * textured * not_asphalt * (0.35 + 0.65 * greenish) * feather
    # Exclude asphalt runway rectangle from canopy height.
    on_runway = (np.abs(X) < 20.0) & (Y > -8.0) & (Y < 1840.0)
    canopy = np.where(on_runway, 0.0, canopy)
    # Blend missing/border pixels cleanly to open valley grass.
    bg = np.array([0.215, 0.262, 0.172], dtype=np.float32)
    lin = bg * (1.0 - feather[..., None]) + lin * feather[..., None]
    canopy = np.where(valid, canopy, 0.0)

    # Pack linear RGB (mapped via sqrt-free UNORM linear storage) + canopy proxy in A.
    # Actually encode RGB as linear UNORM directly so shader needs no pow() per tap!
    level = np.empty((AIR_N, AIR_N, 4), dtype=np.float32)
    level[..., :3] = lin
    level[..., 3] = canopy

    chunks = []
    cur = level
    for mip in range(AIR_LEVELS):
        chunks.append(linear_to_u8(cur).tobytes())
        if mip + 1 < AIR_LEVELS:
            h, w = cur.shape[:2]
            cur = 0.25 * (
                cur[0:h:2, 0:w:2]
                + cur[0:h:2, 1:w:2]
                + cur[1:h:2, 0:w:2]
                + cur[1:h:2, 1:w:2]
            )
    payload = b"".join(chunks)
    expected = (4 * AIR_N * AIR_N - 1) // 3 * 4
    assert len(payload) == expected, f"mip payload {len(payload)} != {expected}"
    print(
        f"airfield: valid={valid.mean()*100:.1f}% canopy(>0.3)={(canopy > 0.3).mean()*100:.1f}% "
        f"grass_lin={lin[(np.abs(X - 60) < 10) & (np.abs(Y - 250) < 10)].mean(0).round(3)} "
        f"woods_lin={lin[(np.abs(X + 120) < 20) & (np.abs(Y + 250) < 20)].mean(0).round(3)}"
    )
    return payload


def main():
    scratch = Path(os.environ["D"])
    match = scratch / "match"
    out_path = Path("assets/kerrville.ground.zst")

    z0 = float(sample(match / "kerz.tif", np.array([0.0]), np.array([0.0]))[0])
    print(f"Origin elevation z0 = {z0:.3f} m")

    near_u16 = build_near_dem(match, z0)
    far_u16 = build_far_dem(match, z0)
    air_u8 = build_airfield_mips(match)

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
    raw = header + near_u16.tobytes() + far_u16.tobytes() + air_u8
    print(f"Raw payload: {len(raw):,} bytes")

    proc = subprocess.run(
        ["zstd", "-9", "-f", "--check", "-o", str(out_path)],
        input=raw,
        check=True,
    )
    assert proc.returncode == 0
    print(f"Wrote {out_path} ({out_path.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
