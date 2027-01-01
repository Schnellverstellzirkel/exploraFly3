"""Separate terrain material fields and ambient exposure from survey measurements."""

import argparse
from pathlib import Path

import corridor
import numpy as np
from returns import SOUTH, WEST, N
from routes import pavement
from scipy import ndimage as nd


def mean2(x):
    return 0.25 * (x[::2, ::2] + x[::2, 1::2] + x[1::2, ::2] + x[1::2, 1::2])


def peak2(x):
    return np.maximum(
        np.maximum(x[::2, ::2], x[::2, 1::2]), np.maximum(x[1::2, ::2], x[1::2, 1::2])
    )


def sky_fraction(ground, high, roofs):
    # Use a common horizon for natural and built structures. Below a
    # porous crown an opaque envelope would overestimate sky loss.
    height = np.nan_to_num(mean2(ground))
    top = height + 0.72 * peak2(np.clip(high, 0.0, 45.0))
    for cx, cy, length, w, theta, eave, rise, *_ in roofs:
        x0, y0 = np.floor(([cx, cy] - np.array([WEST, SOUTH])) / 2).astype(int)
        margin = int(np.ceil(np.hypot(length, w) * 0.25)) + 1
        y, x = np.ogrid[
            max(0, y0 - margin) : min(len(top), y0 + margin + 1),
            max(0, x0 - margin) : min(len(top), x0 + margin + 1),
        ]
        dx = x * 2 + WEST + 1 - cx
        dy = y * 2 + SOUTH + 1 - cy
        a, b = np.cos(theta), np.sin(theta)
        u, v = np.abs(a * dx + b * dy), a * dy - b * dx
        # A negative rise denotes a single slope rising across the span.
        if rise < 0:
            cap = height[y, x] + eave - rise * (0.5 + v / w)
        else:
            cap = height[y, x] + eave + rise * (1.0 - 2.0 * np.abs(v) / w)
        top[y, x] = np.where((2.0 * u < length) & (2.0 * np.abs(v) < w), cap, top[y, x])
    n = len(top)
    pad = 36
    expanded = np.pad(top, pad, mode="edge")
    sky = np.zeros_like(height)
    for angle in np.arange(16) * np.pi / 8:
        slope = np.zeros_like(height)
        for radius in (1, 2, 4, 7, 12, 20, 35):
            dx, dy = np.rint(radius * np.array([np.cos(angle), np.sin(angle)])).astype(int)
            x, y = pad + dx, pad + dy
            barrier = expanded[y : y + n, x : x + n]
            np.maximum(
                slope, (barrier - height - 0.15) * np.float32(0.5 / np.hypot(dx, dy)), out=slope
            )
        # Horizontal cosine-weighted irradiance left above this horizon.
        sky += 1.0 / (1.0 + slope * slope)
    return nd.gaussian_filter(sky / 16.0, 0.56)


def reconstruct(data, weight, fallback):
    # Reconstruct the ground under roofs and plants from nearby reliable
    # samples. Neither the old shadows nor canopy colour belong there.
    value = np.full_like(data, fallback)
    for scale in (10.0, 2.0, 0.48):
        confidence = nd.gaussian_filter(weight, scale)
        numerator = nd.gaussian_filter(weight * data, scale)
        mix = np.clip(confidence / 0.52, 0.0, 1.0)
        value = value * (1.0 - mix) + mix * numerator / np.maximum(confidence, 0.0001)
    return value


def fields(cache):
    def load(name):
        return np.load(cache / (name + ".npy"), mmap_mode="r")

    spectra = load("spectra")
    ground = load("ground")
    high = load("occluders")
    roofs = load("footprints")
    paths = corridor.read(cache)

    # Work in the one-metre frame until the material interfaces are fitted.
    spectrum = spectra.astype(np.float32)
    r, g, b, infra = np.moveaxis(spectrum, 2, 0)
    ndvi = (infra - r) / (infra + r + 1.0)
    luma = 0.21 * r + 0.68 * g + 0.11 * b
    visible = (infra > 0.0) & ~load("roof") & (high < 1.6)
    confidence = (
        visible * np.clip((luma - 56.0) / 57.0, 0.0, 1.0) * np.clip((infra - 48.0) / 56.0, 0.0, 1.0)
    )
    live = np.clip((ndvi + 0.028) * 4.85, 0.0, 1.0)
    # Recover the sun-independent component in a compact neutral basis.
    neutral = np.clip((luma / 254.0) ** 2.12, 0.052, 0.77)
    mineral = pavement(spectrum)
    pale = np.clip((luma - 171.0) / 37.0, 0.0, 1.0) * np.clip((0.085 - ndvi) / 0.08, 0.0, 1.0)
    hard = np.maximum(mineral, pale)
    del spectrum, r, g, b, infra, ndvi, mineral, pale
    # A classified water return is strong evidence but sampling density
    # is sparse. Continue only across the same measured water level.
    wet = load("water") > 0
    z = np.nan_to_num(ground)
    weight = nd.uniform_filter(wet.astype(np.float32), 13)
    level = nd.uniform_filter(z * wet, 13) / np.maximum(weight, 0.00001)
    water = (weight > 0.009) & (np.abs(z - level) < 0.38)
    water = nd.maximum_filter(nd.minimum_filter(nd.maximum_filter(water, 5), 7), 3)
    confidence[water] = 0.0
    # Average reflectance only over trusted observations in each cell.
    w = mean2(confidence)
    tint = reconstruct(mean2(confidence * neutral) / np.maximum(0.001, w), w, 0.23)
    mass = reconstruct(mean2(confidence * live) / np.maximum(0.001, w), w, 0.62)
    # A contiguous yard may extend under a covered canopy. Keep narrow
    # roads tied to the measured centreline, including in shaded gaps.
    hard = np.maximum(hard - 0.02, 0.0) * confidence
    p = nd.gaussian_filter(hard, 0.95) / np.maximum(0.33, nd.gaussian_filter(confidence, 0.95))
    wide = nd.uniform_filter(p, 15) > 0.55
    compact = (p > 0.47) & ~water
    compact = nd.binary_closing(nd.binary_opening(compact), iterations=2)
    d = np.full(N * N, 9.0, np.float32)
    for k, j, gap, *_ in corridor.neighbourhood(
        paths, 1.0, np.array([WEST + 0.5, SOUTH + 0.5]), N, 5.0
    ):
        np.minimum.at(d, k, gap)
    d = d.reshape(N, N)
    compact = (compact & ((d > 1.8) | wide)) | (d < -0.15)
    # Saturate the signed distance outside an 8 m interface band. Near
    # the edge one bilinear lookup can still locate a subtexel boundary.
    distance = nd.distance_transform_edt(compact).astype(np.float32)
    distance -= nd.distance_transform_edt(~compact).astype(np.float32)
    distance -= 0.5 * np.sign(distance)
    distance = np.where((np.abs(d) < 2.1) & ~wide, -d, distance)
    edge = 0.5 + np.clip(mean2(distance), -4.0, 4.0) * 0.125
    access = sky_fraction(ground, high, roofs)
    green = (0.24 + 0.76 * mass) * (1.0 - mean2(water.astype(np.float32)))
    print(
        "Mineral, covered, water", compact.mean(), (access < 0.6).mean(), water.mean(), flush=True
    )
    # Discard sub-code sensor noise before constructing the coarser levels.
    value = np.stack([tint, green, edge, access], axis=2)
    shape = np.array([127.0, 127.0, 255.0, 63.0], np.float32)
    return np.rint(value * shape) / shape


def encode(values):
    channels = np.clip(np.rint(values * 255.0), 0.0, 255.0).astype(np.uint8)
    delta = np.diff(channels, axis=0, prepend=np.zeros_like(channels[:1]))
    return delta.transpose(2, 0, 1).tobytes()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    folder = parser.parse_args().cache
    mapdata = fields(folder)
    np.save(folder / "materials", mapdata)
