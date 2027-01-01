"""Publish the same dated vegetation and canopy estimates to all terrain consumers."""

import hashlib
import subprocess

import exposure
import numpy as np
import quarries
from fetch import work
from scipy import ndimage as ndi

from build import fields, vegetation


def mean(plane, n):
    h, w = plane.shape
    return plane.reshape(h // n, n, w // n, n).mean(axis=(1, 3))


def registered(a, x, y):
    i, j = np.indices(a.shape)
    return ndi.map_coordinates(a, (i - y * 0.1, j - x * 0.1), order=1, mode="nearest")


def refresh(path):
    v = vegetation().copy()
    faces = quarries.local_faces(fields(work / "Stryn.zip", b"Steinbrudd"))
    old = 0.0
    updated = 0.0
    change = 0
    for window in quarries.windows:
        _, west, south, w, h, _ = window
        dtm = quarries.terrain(work, window)
        dom = exposure.height(work, window)
        i, j = 2048 + west // 10, 2048 + south // 10
        sl = np.s_[j : j + h // 10, i : i + w // 10]
        zone = quarries.domain(quarries.survey_mask(window, faces)) >= 0.5
        # The cover lookup has a 10 m bilinear footprint. Include the
        # immediate margin so a cleared bench does not borrow a forest
        # from a mixed sample on the other side of a cut.
        eligible = ndi.maximum_filter(zone, size=5) & (v[sl] != 0)
        rgb, leaves, (dx, dy) = exposure.invert(work, window, zone, dtm)
        # 0.5 m samples are centred at the SW corner of each window.
        gap = dom - dtm
        canopy = mean(exposure.ramp(gap, 2.0, 5.0), 20)
        green = registered(exposure.vigour(rgb), dx, dy)
        # Use the downscaled estimate for mixed observations, preserve
        # the signal above the dense and below the bare endpoints.
        green += 0.68 * (mean(leaves, 10) - registered(exposure.foliage(rgb), dx, dy))
        canopy *= exposure.ramp(green, 0.1, 0.55) * exposure.ramp(green, 0.12, 0.4)
        # Irradiance ratio from the mean normal and Sentinel heading.
        elevation = mean(dtm, 20)
        canopy *= exposure.ramp(elevation - 34.05, -0.2, 2.0)
        gy, gx = np.gradient(elevation, 10.0)
        az, el = np.deg2rad([170.3884, 36.53014])
        d = gx * np.sin(az) + gy * np.cos(az)
        vertical = np.sin(el)
        iso = 0.4 * np.sqrt(1.0 + gx * gx + gy * gy)
        correction = (vertical + iso) / (np.maximum(0.0, vertical - np.cos(el) * d) + iso)
        intensity = registered(0.74 * rgb[..., 1] + 0.26 * rgb[..., 0], dx, dy)
        brightness = 0.5 * np.sqrt(correction * 10.0 * intensity)

        def pack(q):
            return np.floor(np.clip(q, 0.0, 1.0) * 15.0 + 0.5).astype("<u2")

        words = v[sl]
        fresh = (words & 0xF00) | (pack(canopy) << 12) | (pack(green) << 4) | pack(brightness)
        old += (words[eligible] >> 12).sum()
        change += (words[eligible] != fresh[eligible]).sum()
        words[eligible] = fresh[eligible]
        updated += (words[eligible] >> 12).sum()
    print(
        "Revised",
        change,
        "cells. Crown area",
        round(old * 100.0 / 15.0),
        "to",
        round(updated * 100.0 / 15.0),
        "m²",
    )
    subprocess.run(
        ["zstd", "-qf", "-T1", "-6", "--check", f"--stream-size={v.nbytes}", "-o", path],
        input=v.tobytes(),
        check=True,
    )
    print(path, hashlib.sha256(path.read_bytes()).hexdigest())


if __name__ == "__main__":
    refresh(work / "olden.veg")
