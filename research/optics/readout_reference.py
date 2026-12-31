"""Profile the delivered projection on airborne pans. No images are saved."""
import argparse
from pathlib import Path
import sys

import cv2 as cv
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'video'))
from glasses_data import GROUND, field_mask
from glasses_motion import Airborne, CENTRE, pairs_for

FOCAL = 1050.


def basis(p, time):
    """Three angular velocities and three translations divided by altitude."""
    u, v = ((p - CENTRE) / FOCAL).T
    left, right = [4 * np.interp(time, GROUND[:, 0], h) for h in GROUND.T[1:]]
    depth = (p[:, 1] - left - (right - left) * p[:, 0] / 1280) / FOCAL
    zero = np.zeros_like(u)
    return np.stack((np.stack((1+u*u, u*v, -v, depth, zero, -u*depth), axis=1),
                     np.stack((u*v, 1+v*v, u, zero, depth, -v*depth), axis=1)), axis=1)


def velocity(i, before, after):
    """Adjacent-frame flow fit, separate from the long-baseline SIFT matches."""
    w = before.shape[1]
    points = cv.goodFeaturesToTrack(before, 600, .0025, 9, blockSize=5)
    if points is None:
        return None
    pts = points.reshape(-1, 2)
    pts = pts[field_mask(i-1, pts * (1280 / w))]
    if len(pts) < 10:
        return None
    opts = dict(winSize=(17, 17), maxLevel=3)
    nxt, ok, err = cv.calcOpticalFlowPyrLK(before, after, pts, None, **opts)
    rev, status, back = cv.calcOpticalFlowPyrLK(after, before, nxt, None, **opts)
    valid = (ok * status).ravel().astype(bool) & (err.ravel() < 12.) & (back.ravel() < 12.)
    valid &= np.square(rev - pts).sum(axis=1) < (w / 1280) ** 2
    valid &= field_mask(i, nxt * (1280 / w))
    p, q = pts[valid] * (1280 / w), nxt[valid] * (1280 / w)
    if len(p) < 10:
        return None
    h = basis((p + q) * .5, (i - .5) / 30)
    estimate = np.zeros(6)
    mat = h.reshape(-1, 6)
    for _ in range(10):
        residual = h @ estimate - (q - p)
        weights = 1 / np.sqrt(1 + (residual ** 2).sum(axis=1) / .4 ** 2)
        weighted = mat.T * weights.repeat(2)
        estimate = np.linalg.solve(weighted @ mat + np.diag([0, 0, 0, .03, .03, .03]),
                                   weighted @ (q - p).ravel())
    if np.median(np.square(h @ estimate - (q - p)).sum(axis=1)) > 1.5:
        return None
    return 30 * estimate


def rates(movie, pairs):
    needed = {t for pair in pairs for t in pair[:2]}
    motion = {}
    first = min(needed)
    movie.set(cv.CAP_PROP_POS_FRAMES, first - 1)
    for i in range(first - 1, max(needed) + 2):
        ok, image = movie.read()
        if not ok:
            raise ValueError(f'Missing frame {i}')
        current = cv.pyrDown(cv.cvtColor(image, cv.COLOR_BGR2GRAY))
        if i in needed or i - 1 in needed:
            motion[i] = velocity(i, previous, current)
        previous = current
    return {i: .5 * (motion[i] + motion[i+1]) for i in needed
            if motion[i] is not None and motion[i+1] is not None}


def correct(i, p, motion, model):
    x = p - CENTRE
    v = motion[i].copy()
    if model == 'stabilized':
        v[:3] = 0.
    if model == 'legacy':
        d = ((x / CENTRE) ** 2).sum(axis=1, keepdims=True)
        x *= .90 + .04 * d + .005 * d * d
    u = x / FOCAL
    scan = u[:, :1] / np.sqrt(1 + (2 / 3) * np.square(u).sum(axis=1, keepdims=True))
    delta = (basis(p, i / 30) @ v) * scan * -.01281
    if model == 'central':
        delta *= 0.
    # Measure in 720p source pixels with the 1080p delivery bound.
    return CENTRE + x - delta / np.sqrt(1 + (delta ** 2).sum(axis=1, keepdims=True) / (5 / 1.5)**2)


def main(source):
    cv.setNumThreads(1)
    video = cv.VideoCapture(str(source), cv.CAP_FFMPEG, [cv.CAP_PROP_N_THREADS, 1])
    if not video.isOpened() or video.get(cv.CAP_PROP_FPS) != 30.:
        raise ValueError('Expected the local 30 Hz flight video')
    pairs, motion = [], {}
    for start in (1188, 1974, 2256):
        group = pairs_for(start)
        motion.update(rates(video, group))
        pairs.extend((i, j, p, q, line) for i, j, p, q, line in group if i in motion and j in motion)
    video.release()
    for model in ('legacy', 'uncompensated', 'central', 'stabilized'):
        data = [(i, j, correct(i, p, motion, model), correct(j, q, motion, model), line)
                for i, j, p, q, line in pairs]
        scene = Airborne(data, test=True)
        error, _ = scene.residual(FOCAL)
        check = error[scene.test > 0]
        print(model, len(data), 'pairs,', len(check), 'test points, median/p90',
              np.round(np.percentile(check, (50, 90)), 3))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', nargs='?', default='.cache/footage/youtube/glasses-720.mp4')
    main(parser.parse_args().source)
