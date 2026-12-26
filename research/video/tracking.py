#!/usr/bin/env python3
"""Sparse forward/backward image motion. Read coded luma, write numbers only."""

import numpy as np
from scipy.signal import correlate

from clips import ARIZONA, NEVADA, WALES, W


def total(x, side):
    a = np.pad(np.cumsum(np.cumsum(x, axis=0), axis=1), ((1, 0), (1, 0)))
    return a[side:, side:] + a[:-side, :-side] - a[:-side, side:] - a[side:, :-side]


def best(a, b, x, y, radius=12, travel=60):
    """Best integer patch translation, rejecting low texture and ambiguous peaks."""
    m = radius + travel
    h, w = a.shape
    if not (m <= x < w - m and m <= y < h - m):
        return None
    patch = a[y - radius:y + radius + 1, x - radius:x + radius + 1].astype(float)
    patch -= patch.mean()
    energy = np.sum(patch ** 2)
    if energy < 16 * patch.size:
        return None
    search = b[y - m:y + m + 1, x - m:x + m + 1].astype(float)
    sums = total(search, patch.shape[0])
    e = total(search ** 2, patch.shape[0]) - sums ** 2 / patch.size
    corr = correlate(search, patch, mode="valid", method="fft")
    score = corr / np.sqrt(energy * np.maximum(e, 1))
    v, u = map(int, np.unravel_index(np.argmax(score), score.shape))
    peak = score[v, u]
    if peak < 0.80 or abs(u - travel) == travel or abs(v - travel) == travel:
        return None
    score[max(0, v - 4):v + 5, max(0, u - 4):u + 5] = -1
    if peak - score.max() < 0.02:
        return None
    return x + u - travel, y + v - travel, peak


def track(a, b, x, y, radius=12):
    hit = best(a, b, x, y, radius)
    if hit is None:
        return None
    u, v, score = hit
    back = best(b, a, u, v, radius)
    if back is None or (back[0] - x) ** 2 + (back[1] - y) ** 2 > 2:
        return None
    return u - x, v - y, score


def check():
    # Numerical correspondence and rejection checks, independent of actual footage.
    block = np.random.default_rng(42).integers(0, 192, (320, 320), dtype=np.uint8)
    a, b = block[20:270, 56:306], block[50:300, 10:260]
    assert track(a, b + 40, 100, 145)[:2] == (46, -30)
    assert track(a, np.zeros_like(b), 100, 145) is None
    assert track(a, a, 120, 120)[:2] == (0, 0)
    stripes = np.arange(250 * 250).reshape(250, 250) % 17
    assert track(stripes, stripes, 110, 150) is None


def measure(clip, start, boxes, step=None):
    if step is None:
        step = round(float(clip.rate) / 30)
    frames = list(clip.read(start, 2, step))
    print(f"{clip.id} frames {frames[0][0]}→{frames[1][0]} "
          f"at {frames[0][0] / float(clip.rate):.3f} s")
    a, b = frames[0][1], frames[1][1]
    for label, (x0, y0, x1, y1) in boxes.items():
        for r in (12, 16):
            hits = []
            for x in np.linspace(x0, x1, 7, dtype=int):
                for y in np.linspace(y0, y1, 5, dtype=int):
                    result = track(a, b, int(x), int(y), r)
                    if result:
                        hits.append(result)
            if not hits:
                print(f"  {label} {2 * r + 1}: no valid matches")
                continue
            u, v, ncc = np.asarray(hits).T
            magnitude = np.hypot(u, v)
            print(f"  {label:14s} {2 * r + 1}: {len(hits):2d}/35 accepted, "
                  f"median dx/dy {np.median(u):5.1f}/{np.median(v):5.1f}, "
                  f"distance IQR {np.percentile(magnitude, (25, 50, 75))}, "
                  f"median {np.median(magnitude) * float(clip.rate) / (step * W):.3f} "
                  f"widths/s, median NCC {np.median(ncc):.3f}")


if __name__ == "__main__":
    check()
    np.set_printoptions(precision=2, suppress=True)
    for t in (12, 24):
        measure(ARIZONA, t, {
            "port pane": (332, 630, 485, 738),
            "forward pane": (780, 385, 1152, 492),
            "port textile": (538, 820, 686, 932),
        })
    nevada = {
        "near slope": (1524, 156, 1800, 664),
        "ridge": (1104, 102, 1224, 234),
        "harness": (690, 879, 853, 978),
    }
    # Fine scrub changes scale rapidly. Compare a native single interval too.
    for step in (2, 1):
        measure(NEVADA, 20, nevada, step)
    measure(WALES, 98, {
        "near trees": (128, 560, 480, 800),
        "far meadow": (176, 125, 472, 229),
        "harness": (576, 864, 752, 988),
    })
