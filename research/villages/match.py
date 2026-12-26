#!/usr/bin/env python3
"""Numerical sampling of the unchanged Olden photo, scene and withheld draw."""
import json
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

name, region, x, y, width, height = json.loads(Path('research/matching/areas.json').read_text())[3]
if region != 'olden':
    raise ValueError('Photo fixture changed')
root = Path(sys.argv[1])
source = next(Path('.codex-attachments').glob('**/1000154371.jpg'))
images = (source, root / 'empty.png', root / 'olden.png')


def read(file):
    image = np.asarray(Image.open(file))[:, :, :3]
    if image.shape != (786, 1280, 3):
        raise ValueError(f'Native registered resolution required, got {image.shape} in {file}')
    return image[y:y+height, x:x+width].astype(float)


def rms(z):
    return np.sqrt(np.mean(z**2))


def bands(z):
    result = []
    last = z
    for sigma in (1, 2, 4, 8, 16, 32):
        low = ndimage.gaussian_filter(z, sigma)
        result.append(rms(last - low))
        last = low
    return np.array(result)


photo, empty, full = map(read, images)
print(name, f'({x},{y}), {width} x {height}')
print('               mean RGB, luma sigma, RMS bands at 1 2 4 8 16 32 px')
luma = np.array([.2126, .7152, .0722])
for label, image in zip(('photograph', 'withheld', 'rendered'), (photo, empty, full)):
    signal = image @ luma
    print('%10s %s %.2f  %s' % (label, image.mean((0, 1)).round(1), signal.std(), bands(signal).round(2)))

# Use a fixed change threshold to select the draw's visible footprint, independent of photo values.
# Controls move that same mask and retain equal area by removing border pixels in every case.
radius = 21
offsets = [(dx, dy) for dx in range(-radius, radius+1) for dy in range(-radius, radius+1)
           if 11**2 <= dx*dx + dy*dy <= radius**2]
signals = {}
for label, image in zip(('photograph', 'withheld', 'rendered'), (photo, empty, full)):
    signal = image @ luma
    signals[label] = signal - ndimage.gaussian_filter(signal, 3.2)


def compare(name, mask):
    mask[:radius] = mask[-radius:] = False
    mask[:, :radius] = mask[:, -radius:] = False
    if not mask.any():
        raise ValueError(f'No samples for {name}')
    print(name, mask.sum(), 'pixels,', len(offsets), 'equal-area shifted comparisons')
    iy, ix = np.nonzero(mask)
    for label, high in signals.items():
        values = np.array([rms(high[iy + dy, ix + dx]) for dx, dy in offsets])
        print('%10s local RMS %.2f, shifted p10/50/90 %s' %
              (label, rms(high[mask]), np.percentile(values, [10, 50, 90]).round(2)))


mask = np.max(np.abs(full - empty), axis=2) > 16
compare('Native mask', ndimage.binary_dilation(mask, iterations=1))

# A second selection uses only world positions projected through the reference
# camera, independent of both photographed and rendered intensity. The C++
# test writes these centre coordinates with its optional report argument.
if len(sys.argv) > 2:
    yp, xp = np.ogrid[y:y+height, x:x+width]
    distance2 = np.full((height, width), np.inf)
    count = 0
    for line in Path(sys.argv[2]).read_text().splitlines():
        if line.startswith('roof '):
            u, v = map(float, line.partition(',')[0].split()[1:])
            if x+radius <= u < x+width-radius and y+radius <= v < y+height-radius:
                count += 1
                distance2 = np.minimum(distance2, (xp+.5-u)**2 + (yp+.5-v)**2)
    for size in (3, 6, 9):
        compare(f'{count} ridge centres, radius {size}', distance2 <= size**2)
