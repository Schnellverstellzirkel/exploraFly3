"""Measure optical correspondences from the local silent glasses clip.

Run separate stages to bound CPU occupancy. All output is numeric. No decoded
frame, picture, audio, or rendered asset is written to the project.
"""

import argparse
import json
from pathlib import Path
import subprocess

import numpy as np
from scipy.ndimage import gaussian_filter1d

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / ".cache/footage/youtube"
CACHE = ROOT / ".cache/video/measurements"
# Start frame, exclusive end, stride. The 1080p repeat ends before truncation.
WINDOWS = {1188: (1458, 6), 1974: (2145, 5), 2256: (2564, 6), 1368: (1458, 6)}


def luma(first, stop, step=1, wide=False):
    """Read the recorded luma plane. Quarter-frame seek margin avoids rounding ties."""
    path = SOURCE / ("glasses-first.mp4" if wide else "glasses-720.mp4")
    w, h = (1920, 1080) if wide else (1280, 720)
    info = subprocess.check_output([
        "ffprobe", "-v", "error", "-show_entries",
        "stream=codec_type,width,height,r_frame_rate,pix_fmt", "-of", "json", path,
    ])
    stream, = json.loads(info)["streams"]
    if stream != dict(codec_type="video", width=w, height=h,
                      r_frame_rate="30/1", pix_fmt="yuv420p"):
        raise ValueError(f"Unexpected reference {path}: {stream}")
    indices = range(first, stop, step)
    command = [
        "ffmpeg", "-v", "error", "-xerror", "-nostdin", "-threads", "2",
        "-ss", f"{(first - .25) / 30:.8f}", "-i", path, "-map", "0:v:0",
        "-vf", rf"select=not(mod(n\,{step}))", "-fps_mode", "passthrough",
        "-frames:v", str(len(indices)), "-threads", "1",
        "-pix_fmt", "yuv420p", "-f", "rawvideo", "-",
    ]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        try:
            for index in indices:
                payload = process.stdout.read(w * h * 3 // 2)
                if len(payload) != w * h * 3 // 2:
                    raise ValueError(f"Short frame {index} in {path}")
                yield index, np.frombuffer(payload, dtype=np.uint8,
                                           count=w * h).reshape(h, w)
        except BaseException:
            process.kill()
            raise
        if process.wait():
            raise subprocess.CalledProcessError(process.returncode, command)


# Visual annotations at 320 x 180. Seconds, left cutoff, nominal sky boundary,
# lower cutoff at left and right. Only the numerical study uses these masks.
FIELD = np.array([
    [39.6, 0, 48, 88, 84], [41.6, 0, 50, 88, 87], [42, 30, 58, 98, 90],
    [42.6, 123, 53, 128, 88], [43.6, 123, 50, 131, 84], [45, 123, 62, 136, 90],
    [46, 128, 76, 151, 108], [46.6, 120, 88, 160, 119], [47.6, 0, 54, 112, 92],
    [48.5, 50, 68, 124, 102], [65.8, 235, 88, 144, 122], [66.2, 45, 91, 150, 117],
    [67.2, 34, 56, 113, 91], [68.2, 97, 66, 136, 94], [69.2, 0, 69, 106, 82],
    [70.2, 0, 71, 112, 84], [71.2, 45, 63, 140, 80], [75.2, 0, 45, 90, 68],
    [76.2, 12, 56, 116, 88], [77.2, 108, 68, 145, 98], [78.2, 163, 105, 154, 144],
    [79.2, 28, 69, 145, 111], [80.2, 103, 71, 136, 99], [81.2, 66, 58, 124, 88],
    [82.2, 94, 58, 139, 92], [83.2, 133, 66, 146, 101], [84.2, 126, 69, 152, 107],
    [85.2, 140, 63, 150, 94],
])

# Approximate vanishing line of the ground, visually read from the same
# low-resolution overview. Seconds, left and right intercept in the overview.
GROUND = np.array([
    [39.6, 48, 48], [41.6, 51, 50], [42, 63, 45], [42.6, 82, 43],
    [43.6, 86, 33], [45, 82, 49], [46, 91, 67], [46.6, 99, 81],
    [47.6, 74, 57], [48.5, 88, 84], [65.8, 94, 105], [66.2, 90, 104],
    [67.2, 54, 61], [68.2, 74, 55], [69.2, 68, 72], [70.2, 68, 76],
    [71.2, 80, 54], [75.2, 45, 56], [76.2, 53, 62], [77.2, 104, 57],
    [78.2, 100, 111], [79.2, 69, 87], [80.2, 89, 61], [81.2, 80, 52],
    [82.2, 58, 75], [83.2, 63, 70], [84.2, 72, 65], [85.2, 101, 47],
])


def field_mask(index, pts):
    x, y = pts.T / 4
    left, top, y0, y1 = [np.interp(index / 30, FIELD[:, 0], column)
                         for column in FIELD.T[1:]]
    return (x > left) & (y > top - 12) & (y < y0 + (y1 - y0) * x / 320)


def correspondences(start):
    """SIFT on native samples, coordinate normalization, broad projective screening."""
    import cv2 as cv
    cv.setNumThreads(1)
    cv.setRNGSeed(0)
    sift = cv.SIFT_create(nfeatures=1700, contrastThreshold=.012, edgeThreshold=16)
    matcher = cv.BFMatcher(cv.NORM_L2)
    recent, accepted = [], {}
    wide = start == 1368
    for i, frame in luma(start, *WINDOWS[start], wide=wide):
        kp, descriptors = sift.detectAndCompute(frame, None)
        if len(kp) < 10:
            continue
        coords = np.array([p.pt for p in kp]) / (1.5 if wide else 1)
        # Exclude two static overlay bands and image boundaries.
        x, y = coords.T
        keep = (y > 92) & (y < 630) & (x > 12) & (x < 1268)
        coords, descriptors = coords[keep], descriptors[keep]
        for j, prior_pts, prior_desc in recent:
            matches = matcher.knnMatch(prior_desc, descriptors, k=2)
            matches = [(a.queryIdx, a.trainIdx) for a, b in matches
                       if a.distance < .78 * b.distance]
            if len(matches) < 24:
                continue
            ia, ib = np.asarray(matches).T
            p, q = prior_pts[ia], coords[ib]
            field = field_mask(j, p) & field_mask(i, q)
            p, q = p[field], q[field]
            if len(p) < 24 or np.median(np.linalg.norm(p - q, axis=1)) < 48:
                continue
            h, good = cv.findHomography(p, q, cv.USAC_MAGSAC, 5.)
            if h is None or good.sum() < 24:
                continue
            p, q = p[good[:, 0] > 0], q[good[:, 0] > 0]
            speed = np.linalg.norm(np.median(q - p, axis=0))
            if min(np.ptp(p[:, 0]), np.ptp(q[:, 0])) < 440:
                continue
            if speed >= 90 and speed * 30 / (i - j) >= 190:
                accepted[f"{j}_{i}"] = np.column_stack((p, q))
        recent = recent[-4:] + [(i, coords, descriptors)]
    if not accepted:
        raise ValueError("No matching frame pairs")
    print(cv.__version__, start, len(accepted), "pairs,", sum(map(len, accepted.values())),
          "correspondences")
    np.savez(CACHE / f"pairs{start}.npz", **accepted)


# Hand annotations for temporal identity of a small summit. Initial x at
# 0.1 s intervals. Detect a saddle independently to its right.
PEAKS = [
    (161.6, [799, 726, 627, 506, 327, 251, 238, 288, 361, 440, 522, 604, 684, 762, 822]),
    (164.0, [783, 698, 634, 599, 582, 602, 644, 709, 790]),
    (170.4, [797, 652, 518, 401, 302, 220, 157, 117, 87, 72, 71, 85, 152, 274, 436, 631, 790]),
    (172.7, [844, 775, 738, 727, 747, 793]),
]
# Seconds, approximate left and right skyline height in 720p source.
HORIZON = np.array([
    [160.5, 380, 460], [160.8, 386, 461], [161.3, 426, 470], [161.8, 457, 429],
    [162.3, 401, 368], [162.5, 330, 363], [162.8, 311, 397], [163.3, 312, 376],
    [163.8, 368, 390], [164.3, 425, 377], [164.7, 428, 399], [165.2, 367, 398],
    [170, 391, 412], [170.33, 390, 392], [170.67, 365, 333], [171, 326, 307],
    [171.2, 322, 305], [171.7, 372, 315], [172, 423, 376], [172.2, 456, 436],
    [172.7, 476, 426], [173.2, 465, 379], [173.7, 399, 420], [174, 421, 421],
])


def skyline(i, y):
    """Subpixel vertical transition estimate per column near a visible ridge."""
    x = np.arange(1280)
    left, right = [np.interp(i / 30, HORIZON[:, 0], v) for v in HORIZON.T[1:]]
    pos = np.rint(left + (right - left) * x / 1280).astype(int)
    support = np.arange(-42, 43)
    l = y[pos[None] + support[:, None], x].astype(float)
    g = l[:-8] - l[8:]
    u = (g - .007 * support[4:-4, None] ** 2).argmax(axis=0)
    top = g[u, x]
    ids = np.clip(u + np.arange(-6, 7)[:, None], 0, len(g) - 1)
    w = np.maximum(g[ids, x] - .2 * top, 0)
    edge = pos - 42 + 4.5 + (ids * w).sum(axis=0) / np.maximum(w.sum(axis=0), 1e-8)
    above, below = l[u, x], l[u + 8, x]
    sky = l[np.clip(u - np.arange(5, 15)[:, None], 0, len(l) - 1), x].mean(axis=0)
    valid = ((top > 16) & (top < 90) & (above > 151) & (above < 245) &
             (below < 184) & (below > 65) & (abs(above - sky) < 25))
    return edge, valid


def landmarks():
    rows = []
    x = np.arange(1280)
    for begin, guide in PEAKS:
        start = round(begin * 30)
        for i, image in luma(start, start + len(guide) * 3 - 2):
            edge, valid = skyline(i, image)
            if valid.sum() < 100:
                continue
            first = np.interp((i - start) / 3, np.arange(len(guide)), guide)
            y = gaussian_filter1d(np.interp(x, x[valid], edge[valid]), 4)
            relief = y - gaussian_filter1d(y, 25)
            lo = int(first - 25)
            peak = lo + relief[lo:lo + 50].argmin()
            lo = peak + 260
            saddle = lo + relief[lo:min(peak + 405, 1250)].argmax()
            if not (valid[peak] and valid[saddle]):
                continue
            if not (-4.5 < relief[peak] <= -1.6 and 2 <= relief[saddle] < 5.5):
                continue
            rows.append([begin, i / 30, peak + .5, y[peak], saddle + .5, y[saddle]])
    np.save(CACHE / "ridge.npy", rows)
    print(len(rows), "frames with two landmarks")


# Frame number, left and right endpoints for the displaced-threshold bar.
BAR = np.array([
    [4014, 410, 450, 930, 458], [4021, 290, 470, 898, 464],
    [4029, 172, 504, 950, 473], [4037, 104, 545, 1060, 491],
    [4044, 85, 610, 530, 571],
])


def threshold():
    frames = {}
    for i, image in luma(4014, 4045):
        x0, y0, x1, y1 = [np.interp(i, BAR[:, 0], v) for v in BAR.T[1:]]
        width = np.interp(i, BAR[:, 0], [4.4, 6.1, 8.5, 12, 23])
        bins = image[365:705].reshape(340, 320, 4).mean(axis=-1)
        points = []
        for j, v in enumerate(bins.T):
            x = 4 * j + 2
            if not x0 + 3 < x < x1 - 3:
                continue
            expected = (x - x0) / (x1 - x0) * (y1 - y0) + y0 - 365
            dv = np.diff(v)
            top = int(expected - width * .5) + np.arange(-13, 15)
            bot = int(expected + width * .5) + np.arange(-13, 15)
            extent = bot[None] - top[:, None]
            score = dv[top, None] - dv[None, bot] - 3 * abs(extent - width)
            score -= .2 * abs((bot[None] + top[:, None]) / 2 - expected)
            score[extent < 3] = -np.inf
            a, b = np.unravel_index(score.argmax(), score.shape)
            t, u = top[a], bot[b]
            if dv[t] < 6 or dv[u] > -6 or v[t + 1:u + 1].mean() < 165:
                continue
            ext = min(3, (u - t - 1) // 2)
            edges = []
            for idx, sign in ((t, 1), (u, -1)):
                q = idx + np.arange(-ext, ext + 1)
                edges.append(np.average(q + 366, weights=np.maximum(0, dv[q] * sign)))
            points.append([x, *edges])
        if len(points) >= 15:
            frames[str(i)] = np.asarray(points)
    np.savez(CACHE / "bar.npz", **frames)
    print(len(frames), "threshold bar observations")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=["ridge", "bar", *map(str, WINDOWS)])
    stage = parser.parse_args().stage
    CACHE.mkdir(parents=True, exist_ok=True)
    if stage == "bar":
        threshold()
    elif stage == "ridge":
        landmarks()
    else:
        correspondences(int(stage))
