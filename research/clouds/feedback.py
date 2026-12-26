"""Compare GPU ground feedback to an iterative, two-plane radiosity solution.

Build cloudground, run 'build/cloudground --dump >sample.bin' then
'python3 research/clouds/feedback.py sample.bin'. Needs NumPy and SciPy.
"""
import argparse

import numpy as np
from scipy import fft, ndimage

WIDTH = 384
PERIOD = 32768
ALBEDO = .18


def lambertian(height):
    """Irradiance kernel for parallel planes with periodic horizontal coordinates."""
    coords = np.fft.fftfreq(WIDTH) * PERIOD
    kernel = np.zeros((WIDTH, WIDTH))
    for j in range(-3, 4):
        for i in range(-3, 4):
            x = coords[:, None] + PERIOD * i
            y = coords[None, :] + PERIOD * j
            kernel += (height / (height**2 + x*x + y*y))**2 / np.pi
    kernel *= (PERIOD / WIDTH)**2
    # Residual from far repeats is approximately spatially uniform.
    kernel += (1. - kernel.sum()) / kernel.size
    spectrum = fft.rfft2(kernel)
    return lambda x: fft.irfft2(spectrum * fft.rfft2(x))


def feedback(flux, height, kernel, elevation):
    scattered, sky, _, direct = np.moveaxis(flux, 2, 0)
    azimuth = np.deg2rad(245.)
    theta = np.deg2rad(elevation)
    length = height * np.cos(theta) / max(.06, np.sin(theta))
    offset = np.array([np.cos(azimuth), np.sin(azimuth)]) * length * (WIDTH / PERIOD)
    projected = ndimage.shift(direct, -offset, mode="grid-wrap", order=1)
    incident = np.stack((kernel(scattered) + projected, kernel(sky)))
    up = np.zeros_like(incident)
    for _ in range(9):
        up = ALBEDO * kernel(incident + kernel((1. - sky) * up))
    returned = kernel((1. - sky) * up)
    return np.concatenate((up, returned))[:, 1::3, 1::3]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sample")
    args = parser.parse_args()
    levels = {h: lambertian(h) for h in (500, 1500, 2500, 3500)}
    totals = []
    print("Solar elevation, gap, MAE up beam, up sky, returned beam, returned sky")
    with open(args.sample, "rb") as stream:
        for angle in (90, 49, 25, 13, 7, 3):
            flux = np.fromfile(stream, np.uint8, WIDTH**2 * 4).reshape(WIDTH, WIDTH, 4)
            for gap, kernel in levels.items():
                sample = np.fromfile(stream, "<f2", 128**2 * 4).reshape(128, 128, 4)
                target = feedback(flux / 255., gap, kernel, angle)
                error = np.abs(target - np.moveaxis(sample, 2, 0))
                totals.append(error.reshape(4, -1))
                print(f"{angle:2}° {gap:4} m", error.mean(axis=(1, 2)).round(5))
        if stream.read(1):
            raise ValueError("unexpected extra bytes")
    error = np.concatenate(totals, axis=1)
    print("All MAE ", error.mean(axis=1).round(5))
    print("All p99 ", np.quantile(error, .99, axis=1).round(5))
    print("All peak", error.max(axis=1).round(5))


if __name__ == "__main__":
    main()
