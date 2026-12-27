"""Track a shoulder buckle against the airframe in a pilot-facing shot.

Accept a local video-only 640x360 stream of zLqrlcw3DSk at 30000/1001 fps.
The result is a displacement in projected pixels. The camera has not been
calibrated. No angle or anatomical dimension is inferred from this image.
"""

import argparse

import cv2 as cv
import numpy as np


def corners(gray, box):
    x, y, w, h = box
    mask = np.zeros_like(gray)
    mask[y : y + h, x : x + w] = 255
    return cv.goodFeaturesToTrack(gray, 80, 0.008, 3, mask=mask, blockSize=3).reshape(-1, 2)


def flow(a, b, points):
    options = {"winSize": (17, 17), "maxLevel": 2, "minEigThreshold": 1.0e-6}
    p, valid, err = cv.calcOpticalFlowPyrLK(a, b, points, None, **options)
    back, inverse, _ = cv.calcOpticalFlowPyrLK(b, a, p, None, **options)
    use = (valid[:, 0] > 0) & (inverse[:, 0] > 0) & (err[:, 0] < 15)
    return p, use & (np.linalg.norm(back - points, axis=1) < 1.0)


def track(path):
    stream = cv.VideoCapture(path)
    fps = stream.get(cv.CAP_PROP_FPS)
    assert abs(fps - 30000 / 1001) < 0.001
    start, stop = int(np.ceil(566.08 * fps)), int(np.ceil(567.49 * fps))
    stream.set(cv.CAP_PROP_POS_FRAMES, start)
    old = None
    samples = []
    for frame in range(start, stop):
        image = cv.cvtColor(stream.read()[1], cv.COLOR_BGR2GRAY)
        assert image.shape == (360, 640)
        if old is None:
            marker = corners(image, (529, 236, 103, 71))
            strap = corners(image, (314, 230, 41, 23))
            origin = np.vstack((marker, strap))
            is_buckle = np.arange(len(origin)) >= len(marker)
            xy = origin
            ok = np.ones(len(xy), dtype=bool)
        else:
            xy, good = flow(old, image, xy)
            ok &= good
        old = image
        samples.append(xy - origin)
    stream.release()
    samples = np.stack(samples)

    def displacement(region):
        select = ok & region
        print("tracks", select.sum())
        assert select.sum() >= 3
        return np.median(samples[:, select], axis=1)

    body = displacement(is_buckle)
    aircraft = displacement(~is_buckle)
    delta = body - aircraft
    print(f"static feature excursion {np.max(np.linalg.norm(aircraft, axis=1)):.2f} px")
    for index in range(0, len(samples), 3):
        print("{:.3f} {:6.2f} {:6.2f}".format((start + index) / fps, *delta[index]))
    end = np.median(delta[-6:, 0])
    path_x = delta[:, 0] / end
    ten, ninety = [np.argmax(path_x > p) for p in (0.1, 0.9)]
    print(f"horizontal excursion {end:.2f} pixels, 10-90 {(ninety - ten) / fps:.3f} s")


if __name__ == "__main__":
    cv.setNumThreads(1)
    args = argparse.ArgumentParser()
    args.add_argument("movie")
    track(args.parse_args().movie)
