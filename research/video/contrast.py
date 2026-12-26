#!/usr/bin/env python3
"""Local code-value contrasts in the three reference windows, never scene radiance."""

import numpy as np

from clips import ARIZONA, NEVADA, WALES


def patch(planes, rect):
    x0, y0, x1, y1 = rect
    assert 0 <= x0 < x1 <= 1920 and 0 <= y0 < y1 <= 1080
    assert all(v % 2 == 0 for v in rect)
    return [np.median(p[y0 // d:y1 // d, x0 // d:x1 // d])
            for p, d in zip(planes, (1, 2, 2))]


def arch_trace(frame, y, cb, cr):
    """Track only the small warm feature over the dark arch, in native coordinates."""
    b = cb[63:177, 710:825]
    r = cr[63:177, 710:825]
    luma = y[126:354:2, 1420:1650:2]
    rows = []
    for cutoff in (124, 126, 128):
        cy, cx = np.where((b < cutoff) & (r > 122) & (luma > 78) & (luma < 146))
        if not len(cy):
            rows.append("-")
            continue
        weights = 128.0 - b[cy, cx]
        x0 = np.average(1420 + 2 * cx, weights=weights)
        y0 = np.average(126 + 2 * cy, weights=weights)
        rows.append(f"{x0:.1f},{y0:.1f} (n={len(cy)})")
    print(f"arch {frame:3d} Cb<124/126/128:", *rows)


def sample(clip, boxes, start, count, step, inspect=None):
    samples = []
    for frame, *planes in clip.read(start, count, step):
        samples.append([patch(planes, rect) for rect in boxes])
        if inspect:
            inspect(frame, *planes)
    first = frame - (count - 1) * step
    print(f"{clip.id} frames {first}..{frame}, stride {step}, n={count}, "
          f"{first / float(clip.rate):.3f}–{frame / float(clip.rate):.3f} s")
    return np.array(samples)


def contrast(label, samples):
    # Subtract the mean of two symmetrically placed comparison patches.
    # Calculate paired differences within the frame before aggregating in time.
    residual = samples[:, 0] - samples[:, 1:3].mean(axis=1)
    print(f"{label}: Y' centre/flanks {np.median(samples[:, :3, 0], axis=0)}, "
          f"ΔY' P10/P50/P90 {np.percentile(residual[:, 0], (10, 50, 90))}, "
          f"ΔCb/ΔCr {np.median(residual[:, 1:], axis=0)}")


def run():
    np.set_printoptions(precision=2, suppress=True)
    panes = [(342, 644, 486, 736), (816, 402, 1104, 474), (1454, 644, 1598, 736),
             (938, 602, 1024, 664)]
    for start in (11.5, 24):
        values = sample(ARIZONA, panes, start, 12, 6)
        print("left, forward, right, through combiner, each Y'/Cb/Cr:")
        print(np.median(values, axis=0))
        delta = values[:, (0, 2, 3)] - values[:, 1:2]
        print("left, right and combiner minus forward, median Y'/Cb/Cr:")
        print(np.median(delta, axis=0))

    ghost = [(1548, 270, 1572, 292), (1474, 270, 1498, 292), (1622, 270, 1646, 292),
             (440, 202, 460, 222), (1206, 952, 1266, 980)]
    values = sample(ARIZONA, ghost, 14, 21, 3, arch_trace)
    for label, region in (("before", slice(0, 4)), ("during", slice(8, 16)),
                          ("after", slice(18, 21))):
        contrast("ghost " + label, values[region])
        print("port frame and dark deck", np.median(values[region, 3:, 0], axis=0))

    card = [(364, 562, 390, 594), (264, 562, 290, 594), (464, 562, 490, 594)]
    for start, count in ((17, 18), (34.2, 4), (35, 8)):
        contrast("card", sample(NEVADA, card, start, count, 12))

    spot = [(1516, 654, 1556, 686), (1516, 566, 1556, 598), (1516, 742, 1556, 774)]
    for start in (55.25, 83):
        contrast("rounded image", sample(WALES, spot, start, 18, 6))


if __name__ == "__main__":
    run()
