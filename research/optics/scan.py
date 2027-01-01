"""Summarize scan.cpp runs, 1080p stills and an optional local Traveler reference."""
from pathlib import Path
import subprocess
import sys

import cv2 as cv
import numpy as np

cv.setNumThreads(1)
weights = np.array([.2126, .7152, .0722])


def image(path):
    rgb = cv.imread(str(path), cv.IMREAD_COLOR)
    if rgb is None:
        raise ValueError(f'Cannot decode {path}')
    return rgb[:, :, ::-1]


def still(path):
    y = image(path) @ weights
    if y.shape != (1080, 1920):
        raise ValueError(f'Expected a 1920×1080 level view in {path}')
    for label, cut in [('plate', y[698:841, 877:1074]), ('chart', y[663:762, 736:825]),
                       ('cloud', y[60:255, 1100:1560])]:
        rms = np.sqrt(.5 * sum(np.mean(np.diff(cut, axis=k)**2) for k in (0, 1)))
        print(label, 'p10/50/90', np.percentile(cut, [10, 50, 90]).round(2),
              f'adjacent RMS {rms:.2f}  above 248 {100 * np.mean(cut > 248):.2f}%')


def temporal(label, rgb):
    y = rgb @ weights
    sigma = np.sqrt(np.mean(np.var(y, axis=0)))
    step = np.sqrt(np.mean(np.diff(y, axis=0)**2))
    print(label, f'mean {y.mean():.2f}  temporal RMS {sigma:.3f}  step RMS {step:.3f}')


def reference(path):
    data = subprocess.check_output([
        'ffmpeg', '-v', 'error', '-threads', '1', '-ss', '131', '-i', str(path),
        '-vf', 'crop=480:380:800:442,scale=240:190:flags=area', '-frames:v', '24',
        '-threads', '1', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-'])
    temporal('Traveler reference', np.frombuffer(data, np.uint8).reshape(24, 190, 240, 3))


def run(path):
    if (path / 'level.png').exists():
        still(path / 'level.png')
    for name in ('phase', 'traveler', 'landing', 'glasses'):
        if not (path / f'{name}0.png').exists():
            continue
        crop = np.s_[114:244, 428:532] if name == 'phase' else np.s_[221:411, 400:640]
        frames = []
        for i in range(24):
            im = image(path / f'{name}{i}.png')
            if im.shape != (540, 960, 3):
                raise ValueError('Phase and landing crops require 960×540 images')
            frames.append(im[crop].copy())
        temporal(name, np.stack(frames))

    scans = {}
    for name in ('motion', 'replay', 'tele', 'bench'):
        log = path / f'{name}.log'
        if not log.exists():
            continue
        rows = [line.split(',')[1:] for line in log.read_text().splitlines()
                if line.startswith(name) and line[len(name):].split(',')[0].isdecimal()]
        v = scans[name] = np.array(rows, float)
        if len(v) != 121 or not np.array_equal(v[:, 0], np.arange(121)):
            raise ValueError(f'Incomplete sequence in {log}')
        ev = np.log2(v[:, 2])
        print(name, f'EV span {np.ptp(ev):.4f}  peak step {np.max(abs(np.diff(ev))):.4f}')
        if name == 'bench':
            for label, index in [('meter', 5), ('resolve', 6), ('GPU', 7)]:
                print(label, 'ms p50/95', np.percentile(v[:, index], [50, 95]).round(4))
    if 'motion' in scans and 'replay' in scans:
        # Match the shader uniforms. Live gain is double before upload
        # and a recorded sample has already passed through ambient.w.
        a, b = [scans[name][:, (2, 3, 4, 9)].astype(np.float32)
                for name in ('motion', 'replay')]
        print('max gain, focus, blur and shutter differences', np.abs(a - b).max(axis=0))
        errors = []
        for i in range(0, 121, 4):
            a, b = [image(path / f'{s}{i}.png') for s in ('motion', 'replay')]
            d = cv.absdiff(a, b)
            errors.append((d.max(), d.mean(), np.count_nonzero(d)))
        peak, mean, count = zip(*errors)
        print('replay RGB error max/mean, changed samples', max(peak), np.mean(mean), sum(count))


if __name__ == '__main__':
    for item in map(Path, sys.argv[1:]):
        print(item)
        if item.is_dir():
            run(item)
        elif item.suffix.lower() == '.png':
            still(item)
        else:
            reference(item)
