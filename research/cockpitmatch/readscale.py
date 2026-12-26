"""Read-only numerical sweeps of gauge tick marks from local reference photographs."""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.signal import find_peaks


def read(path, shape):
    with Image.open(path) as source:
        if source.size != shape or source.mode != "RGB":
            raise ValueError(f"{path} expected RGB pixels at {shape}")
        pixels = np.asarray(source)
        assert not pixels.flags.writeable
        return pixels


def sweep(pixels, centre, axial, skew, rings, sigma):
    # Raw sample coordinates only. These parameters account approximately
    # for the face's axial compression and shear in the printed photograph.
    x, y = centre
    r = int(max(b for a, b in rings) * 1.3)
    left, top = int(x) - r, int(y) - r
    yp, xp = np.mgrid[top:top+2*r, left:left+2*r]
    xp, yp = xp - x - skew*(yp-y), (y-yp)/axial
    angle = np.rad2deg(np.arctan2(xp, yp)) % 360
    radius = np.hypot(xp, yp)
    level = pixels[top:top+2*r, left:left+2*r].mean(axis=-1)
    for lower, upper in rings:
        # Aggregate luminance directly from the original sample locations.
        mask = (radius >= lower) & (radius <= upper)
        theta, intensity = angle[mask], level[mask]
        # A local stencil avoids a samples × 360 weight matrix.
        close = np.rint(theta).astype(int)
        width = int(np.ceil(6 * sigma))
        total, mass = np.zeros(360), np.zeros(360)
        for offset in range(-width, width + 1):
            nearest = close + offset
            weight = np.exp(-.5 * ((theta - nearest) / sigma)**2)
            total += np.bincount(nearest % 360, weights=weight * intensity, minlength=360)
            mass += np.bincount(nearest % 360, weights=weight, minlength=360)
        assert np.all(mass > 0)
        brightness = total / mass
        # Pad to handle an angular maximum across 0/360.
        wrap = np.pad(brightness, 12, mode="wrap")
        peaks = find_peaks(wrap, prominence=8, distance=4)[0] - 12
        peaks = peaks[(peaks >= 0) & (peaks < 360)]
        order = np.argsort((peaks + 180) % 360)
        print(f"Radii {lower:.1f} to {upper:.1f} px. Clockwise deg=mean intensity")
        print(" ".join(f"{p}={brightness[p]:.0f}" for p in peaks[order]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('photo', type=Path, help='Original 1953 Fig. 2 spread (JPEG)')
    parser.add_argument('--radio', type=Path, help='AeroAntique DSCN7746, ID-14 (JPEG)')
    args = parser.parse_args()
    image = read(args.photo, (2130, 1076))
    sweep(image, (475.5, 389), .89, .08, [(30.2, 34.3), (25, 30), (16, 20)], 1.3)
    if args.radio:
        photo = read(args.radio, (1024, 768))
        sweep(photo, (542, 379), 1., 0, [(219, 253), (206, 220)], .7)


if __name__ == '__main__':
    main()
