"""Measure native cloud and mist crops. Supply still / film directories and optional DVIDS 835450."""
import argparse
from pathlib import Path

import cv2 as cv
import numpy as np


boxes = {
    # x, y, width, height in a 1920 x 1080 capture
    "geir": (115, 386, 230, 58),
    "river": (1030, 42, 405, 210),
    "ice": (85, 0, 625, 300),
}


def crop(image, box):
    assert image.shape[:2] == (1080, 1920)
    x, y, w, h = box
    bgr = image[y:y+h, x:x+w].astype(np.float32)
    return bgr @ np.array([.0722, .7152, .2126], np.float32)


def contrast(y):
    def rms(a):
        return np.sqrt(np.mean(a * a))

    def blur(s):
        return cv.GaussianBlur(y, (0, 0), s)

    fine = rms(blur(1.) - blur(2.))
    coarse = rms(blur(4.) - blur(8.))
    span = np.percentile(y, 95) - np.percentile(y, 5)
    print(f"Y' {y.mean():6.2f}  span {span:5.1f}  >=247 {100*(y >= 247).mean():4.1f}%  "
          f"fine/coarse {fine:.3f}/{coarse:.3f} ({fine/coarse:.3f})")


def sequence(path, box, start=0.):
    cap = cv.VideoCapture(str(path))
    assert cap.isOpened()
    fps = cap.get(cv.CAP_PROP_FPS)
    assert abs(fps - 60.) < .1
    if start:
        cap.set(cv.CAP_PROP_POS_FRAMES, round(fps * start))
    frames = []
    for _ in range(24):
        ok, image = cap.read()
        assert ok, path
        frames.append(crop(image, box))
    cap.release()
    return np.stack(frames)


def motion(frames):
    # Reject tracks that miss their start by over one pixel on the reverse trip.
    speeds, total = [], 0
    gray = np.uint8(np.round(frames))
    for a, b in zip(gray, gray[1:]):
        p = cv.goodFeaturesToTrack(a, 100, .02, 8)
        if p is None:
            continue
        q, ok, _ = cv.calcOpticalFlowPyrLK(a, b, p, None)
        back, good, _ = cv.calcOpticalFlowPyrLK(b, a, q, None)
        valid = (ok * good > 0) & (np.linalg.norm(back-p, axis=2) < 1)
        speeds.extend(np.linalg.norm(q-p, axis=2)[valid])
        total += len(p)
    delta = np.sqrt(np.mean(np.diff(frames, axis=0)**2))
    print(f"ΔY' RMS {delta:.2f}  tracks {len(speeds)}/{total}  "
          f"median {np.median(speeds):.2f} px/frame")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    parser.add_argument("--ref", type=Path, help="F-15E low-level aerials at 59.94 fps")
    args = parser.parse_args()
    cv.setNumThreads(1)
    if args.ref:
        ref = sequence(args.ref, (1295, 0, 625, 300), 25.)
        print("835450 @25s")
        contrast(ref[0])
        motion(ref)
    for folder in args.folders:
        for name, box in boxes.items():
            still = folder / (name + ".png")
            film = folder / (name + ".mkv")
            if still.exists():
                print(still, end="  ")
                contrast(crop(cv.imread(str(still)), box))
            if film.exists():
                print(film, end="  ")
                motion(sequence(film, box))


if __name__ == "__main__":
    main()
