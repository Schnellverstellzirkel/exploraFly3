"""Measure geometry on actual decoded game pictures. See readout.md."""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np


def features(image, detector, subsample):
    if subsample:
        image = cv.pyrDown(image)
    points, d = detector.detectAndCompute(image, None)
    return (2 if subsample else 1) * np.array([k.pt for k in points]) + .5, d


def matches(left, right):
    x, a = left
    y, b = right
    pairs = cv.BFMatcher().knnMatch(a, b, k=2)
    i, j = np.array([(u.queryIdx, u.trainIdx) for u, v in pairs
                     if u.distance < .65 * v.distance]).T
    return x[i], y[j]


def error(p, q, first, last, layer):
    # The eye-to-eye baseline and first image ray determine a plane.
    # Rotate its normal into the second camera to get an epipolar line.
    i = 3 + layer * 12
    a, b = first[i:i+12], last[i:i+12]

    def rays(x, f):
        return np.column_stack((x - [960, 540], np.full(len(x), f)))

    world = rays(p, first[2]) @ a[3:].reshape((3, 3))
    plane = np.cross(world, b[:3] - a[:3]) @ b[3:].reshape((3, 3)).T
    norm = np.linalg.norm(plane[:, :2], axis=1)
    return np.abs((plane * rays(q, last[2])).sum(axis=1)) / np.maximum(1e-12, norm)


def motion(path, poses):
    video = cv.VideoCapture(str(path), cv.CAP_FFMPEG, [cv.CAP_PROP_N_THREADS, 1])
    detector = cv.SIFT_create(nfeatures=1300, contrastThreshold=.015)
    errors = []
    for i, pose in enumerate(poses):
        ok, image = video.read()
        if not ok or image.shape[:2] != (1080, 1920):
            raise ValueError(f'Expected 1920 by 1080 at frame {i} of {path}')
        current = features(cv.cvtColor(image, cv.COLOR_BGR2GRAY), detector, True)
        if i:
            p, q = matches(last, current)
            errors.extend(np.minimum(error(p, q, poses[i-1], pose, 0),
                                     error(p, q, poses[i-1], pose, 1)))
        last = current
    video.release()
    return errors


def main(folder):
    cv.setNumThreads(1)
    detector = cv.SIFT_create(nfeatures=4000, contrastThreshold=.015)
    a, b = [features(cv.cvtColor(cv.imread(str(folder / name)), cv.COLOR_BGR2GRAY),
                     detector, False) for name in ('lens.png', 'river.png')]
    x, y = matches(a, b)
    print('still', len(x), np.percentile(np.linalg.norm(x-y, axis=1), [50, 90]).round(3))
    poses = np.loadtxt(folder / 'poses').reshape((3, 18, 27))
    for name, sequence in zip(('glance', 'panel', 'bank'), poses):
        residuals = motion(folder / f'{name}.mp4', sequence)
        print(name, len(residuals), np.percentile(residuals, [50, 90]).round(3))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    main(parser.parse_args().folder)
