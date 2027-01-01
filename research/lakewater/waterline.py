"""Measure detail and coherent horizontal stripes in native water crops.

Use original frames without registration or resizing. Temporal differences
include movement of the water and the camera.
"""
import argparse

import cv2
import numpy as np
from scipy.ndimage import gaussian_filter1d


# Each region is (name, left, top, width, height).
windows = {
    'chase': [('far', 120, 475, 270, 94), ('cloud', 127, 620, 265, 185)],
    'zoom': [('upper', 100, 490, 485, 230), ('lower', 130, 660, 600, 243)],
    'pan': [('fjord', 369, 433, 270, 94)],
    'ship': [('waves', 5, 655, 270, 94)],
    'still': [('ridge', 1510, 1520, 270, 94)],
    'high': [('outer', 2300, 1900, 270, 94)],
    'offshore': [('open', 120, 168, 960, 485)],
    'bank': [('surf', 400, 670, 900, 175)],
    'bay': [('bottom', 120, 435, 192, 128)],
}
counts = {'chase': 28, 'zoom': 16, 'pan': 14}


def frames(pose, path):
    if pose not in counts:
        frame = cv2.imread(path, cv2.IMREAD_COLOR)
        if frame is None:
            raise ValueError(f'Cannot open {path}')
        yield frame
        return
    clip = cv2.VideoCapture(path)
    try:
        if pose == 'pan':
            clip.set(cv2.CAP_PROP_POS_MSEC, 16890.)
        for _ in range(counts[pose]):
            ok, frame = clip.read()
            if not ok:
                raise ValueError(f'Need {counts[pose]} frames from {path}')
            yield frame
    finally:
        clip.release()


def report(name, y):
    lines = y.mean(axis=2)
    bands = gaussian_filter1d(lines, 1, axis=1) - gaussian_filter1d(lines, 8, axis=1)
    row_rms = bands.std(axis=1)
    contrast = y.std(axis=(1, 2))
    ratio = row_rms / np.maximum(1e-6, contrast)
    detail = y - gaussian_filter1d(y, 1, axis=1)
    print(f'{name}   Y {y.mean():.3f}   contrast {contrast.mean():.3f}'
          f'   row RMS {row_rms.mean():.3f}   ratio {ratio.mean():.3f}'
          f'   fine RMS {detail.std(axis=(1, 2)).mean():.3f}')
    if len(y) > 1:
        change = np.abs(np.diff(y, axis=0))
        print(f'  adjacent |ΔY| mean {change.mean():.3f}   p99 {np.percentile(change, 99):.3f}')
    else:
        bright = y[0] - cv2.GaussianBlur(y[0], (0, 0), 8.)
        print(f'  Y > 175 {100*np.mean(y > 175.):.3f}%'
              f'   Y > local + 20 {100*np.mean(bright > 20.):.3f}%')


def measure(pose, path):
    luma = np.array([.2126, .7152, .0722], dtype=np.float32)
    crops = {name: [] for name, *_ in windows[pose]}
    for frame in frames(pose, path):
        if pose in ('chase', 'zoom') and frame.shape[:2] != (1080, 1920):
            raise ValueError('Use the native 1920 × 1080 flight export')
        for name, x, y, w, h in windows[pose]:
            rgb = frame[y:y+h, x:x+w, ::-1]
            if rgb.shape != (h, w, 3):
                raise ValueError('The frame does not contain the full crop')
            crops[name].append(rgb @ luma)
    for name, values in crops.items():
        report(name, np.stack(values))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pose', choices=windows)
    parser.add_argument('path')
    args = parser.parse_args()
    measure(args.pose, args.path)
