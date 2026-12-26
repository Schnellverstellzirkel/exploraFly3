"""Read selected source frames and report exposure statistics. No image output."""
import sys
import numpy as np
from footage import frames

segments = {
    743229: [(5, 10), (18, 23), (26, 38), (45, 63), (70, 83)],
    720624: [(0, 10), (30, 42), (50, 60), (104, 116), (141, 155), (169, 176)],
}


def analyze(clip, start, end):
    rows = []
    for _, y, cb, cr in frames(clip, start, end, 15):
        hist = np.cumsum(np.bincount(y.ravel(), minlength=256)) / y.size
        levels = np.searchsorted(hist, [.001, .01, .05, .50, .95, .99, .999])
        # Average squared chroma magnitude of brightest blocks, rejecting boundaries
        high = y.reshape(288, 2, 512, 2).min(axis=(1, 3)) >= levels[-2] - 4
        sat = (cb[high].astype(float) - 128)**2 + (cr[high].astype(float) - 128)**2
        rows.append([*levels, 100*hist[16], 100*(1-hist[234]), np.sqrt(sat.mean()) if sat.size else 0])
    rows = np.array(rows)
    step = np.abs(np.diff(rows[:, 3:6], axis=0))
    print(f'{clip} {start:3} {end:3} {len(rows):3}', end=' ')
    print(*[f'{v:6.2f}' for v in rows.mean(axis=0)], end=' ')
    print(*[f'{v:5.1f}' for v in np.percentile(step, 95, axis=0)])


if __name__ == '__main__':
    print("Clip   from  to   n   p.1    p1      p5     p50    p95    p99   p99.9    lo%    hi%   Ctop  d50   d95   d99")
    for number in sys.argv[1:] or segments:
        clip = int(number)
        for start, end in segments[clip]:
            analyze(clip, start, end)
