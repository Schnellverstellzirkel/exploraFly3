"""Measure fine ripple contrast in a native 256 × 96 image crop."""
import argparse

import cv2
import numpy as np


def spectrum(rgb):
    rgb = rgb.astype(float) / 255.
    light = np.where(rgb <= .04045, rgb / 12.92, ((rgb + .055) / 1.055)**2.4)
    y = light @ np.array([.2126, .7152, .0722])
    h, w = y.shape
    window = np.outer(np.hanning(h + 1)[:-1], np.hanning(w + 1)[:-1])
    mean = np.sum(y * window) / window.sum()
    if mean <= 0.:
        raise ValueError('A black patch has no relative contrast')
    # Parseval normalization for a two-sided spectrum and a separable
    # Hann window. A constant linear change of exposure cancels out.
    power = np.abs(np.fft.fft2(window * (y / mean - 1.)))**2
    power /= y.size * np.sum(window**2)
    x = np.fft.fftfreq(w)[None, :]
    f = np.hypot(x, np.fft.fftfreq(h)[:, None])

    def rms(mask):
        return 100 * np.sqrt((power * mask).sum())

    return rms(f >= 1/64), rms(f >= 1/8), rms(np.abs(x) >= 1/16)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image')
    parser.add_argument('left', type=int)
    parser.add_argument('top', type=int)
    args = parser.parse_args()
    image = cv2.imread(args.image, cv2.IMREAD_COLOR)
    if image is None:
        raise OSError(args.image)
    x, y = args.left, args.top
    if x < 0 or y < 0 or x + 256 > image.shape[1] or y + 96 > image.shape[0]:
        raise ValueError('Crop must lie inside image')
    contrast, fine, across = spectrum(image[y:y+96, x:x+256, ::-1])
    print(f'RMS contrast {contrast:.2f}%  fine {fine:.2f}%  across {across:.2f}%')


if __name__ == '__main__':
    main()
