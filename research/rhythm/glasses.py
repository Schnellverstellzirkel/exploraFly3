"""Numerical measurement only. Input is an existing silent reference clip."""
from pathlib import Path
import subprocess
import sys
import cv2 as cv
import numpy as np

cv.setNumThreads(1)
src = Path('.cache/footage/youtube/glasses-720.mp4')
out = Path('.cache/rhythm/meta')
out.mkdir(exist_ok=True, parents=True)
W, H, fps = 1280, 720, 30


def luma(first=0, stop=5832):
    """Stream native limited range Y', using PTS from the 30 Hz source."""
    cmd = ['ffmpeg', '-v', 'error', '-threads', '1', '-ss', str(first / fps),
           '-i', str(src), '-frames:v', str(stop - first), '-vf', 'extractplanes=y',
           '-pix_fmt', 'gray', '-threads', '1', '-f', 'rawvideo', '-']
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as video:
        for i in range(first, stop):
            data = video.stdout.read(W * H)
            if len(data) != W * H:
                raise RuntimeError(f'Missing frame {i}')
            yield i, np.frombuffer(data, np.uint8).reshape((H, W))
        if video.wait():
            raise RuntimeError('Decoding failed')


def allow(p, i):
    x, y = p.T
    valid = (x > 14) & (x < W - 14) & (y > 14) & (y < H - 14)
    valid &= ~((x < 400) & (y < 106))
    valid &= ~((x > 940) & (y > 625))
    if i < 240 or 118 * fps <= i < 126 * fps or i >= 189 * fps:
        valid &= ~((x < 825) & (y > 383))
    return valid


def keypoints(img, i):
    points = cv.goodFeaturesToTrack(img, 420, .0025, 10, blockSize=5)
    if points is None:
        return np.empty((0, 2), np.float32)
    p = points.reshape(-1, 2)
    return p[allow(p * 2, i)]


def step(a, b, points, i):
    params = dict(winSize=(17, 17), maxLevel=3,
                  criteria=(cv.TERM_CRITERIA_COUNT | cv.TERM_CRITERIA_EPS, 16, .01))
    if len(points) < 3:
        return np.empty((0, 4), np.float32)
    q, status, error = cv.calcOpticalFlowPyrLK(a, b, points, None, **params)
    r, rev, err = cv.calcOpticalFlowPyrLK(b, a, q, None, **params)
    good = allow(q * 2, i)
    good &= (status * rev).ravel().astype(bool)
    good &= (error.ravel() < 12.) & (err.ravel() < 12.)
    good &= np.square(r - points).sum(axis=1) < .5 ** 2
    return np.hstack([points[good], q[good]]) * 2


def flow(first, stop):
    """Candidate cuts via photometric and forward/backward flow checks."""
    before = None
    data, summary = [], []
    for i, img in luma(max(0, first - 1), stop):
        b = cv.pyrDown(img)
        if before is not None:
            pts = keypoints(a, i - 1)
            rows = step(a, b, pts, i)
            d = cv.absdiff(img[3::7, 3::7], before[3::7, 3::7])
            dist = np.linalg.norm(rows[:, 2:] - rows[:, :2], axis=1)
            speed = np.median(dist) if len(dist) else np.nan
            summary.append([i, img[3::7, 3::7].mean(), d.mean(), (d > 32).mean(),
                            len(pts), len(rows), speed])
            data.append(np.column_stack([np.full(len(rows), i, np.float32), rows]))
        a, before = b, img
    np.save(out / f'flow-{first:04d}', np.concatenate(data))
    np.savetxt(out / f'cuts-{first:04d}.csv', summary, delimiter=',', fmt='%.5f',
               header='frame,mean,sad,over32,points,tracked,px')


if __name__ == '__main__':
    flow(int(sys.argv[1]), int(sys.argv[2]))
