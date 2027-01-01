"""Measure detail on the moving Kerrville glare shield at native 30 Hz.

Example: python3 -m research.traveler.pile pilot.mp4 before.mp4 after.mp4
Build survey-receivers first. Input movies stay local.
"""

import argparse
from pathlib import Path

import numpy as np

from research.optics.chromatic import frames
from research.traveler import compare, sunlight


def sample(path, start, lookup):
    w = compare.WIDTH
    # Pixel, eight immediate neighbours, then two four-pixel chords.
    offsets = np.array(
        [0, -w - 1, -w, -w + 1, -1, 1, w - 1, w, w + 1, -4 * w, 4 * w, -4, 4]
    )
    result = np.empty((*lookup.shape, 4), np.float32)
    for i, (luma, _, _) in enumerate(frames(path, start, len(lookup))):
        k = lookup[i]
        p = luma.ravel()[np.maximum(k[:, None], 4 * w) + offsets].astype(np.float32)
        row = result[i]
        row[:, 0] = p[:, 0]
        row[:, 1] = p[:, 0] - p[:, 1:9].mean(axis=1)
        # Limit the contribution of bright seams or foreground hardware.
        change = np.minimum(35, np.abs(p[:, 9:] - p[:, 0:1]))
        row[:, 2:] = change.reshape(-1, 2, 2).mean(axis=-1)
        row[k < 0] = 0
    return result


def groups(survey, source):
    # Keep support fixed for every render. Require both the estimated blade
    # footprint and a dark pulse in the actual recording for the shaded set.
    neighbour = np.minimum(np.roll(source, 1, 0), np.roll(source, -1, 0))
    t, j = np.nonzero((source > 25) & (source < 170) & (neighbour > 60))
    cover = survey.coverage([-0.34, 0.90, 0.39], t, np.flatnonzero(~survey.enamel)[j])
    pulse = sunlight.pulse(source)[t, j]
    bright = (pulse < 7) & (source[t, j] > 86) & (cover < 0.02) & (neighbour[t, j] > 82)
    shade = (pulse > 20) & (cover > 0.62)
    inside = (t > 0) & (t < len(source) - 1)
    # Development bursts start at source seconds 120, 129, 135 and 139.
    # Exclude both adjacent frames when holding out the rest of the landing.
    reserved = inside.copy()
    for start in (2, 11, 17, 21):
        reserved &= (t < start * 30 - 1) | (t >= (start + 3) * 30 + 1)
    # The receiver and its loop of cable obscure part of the right-hand
    # cloth. Also report the points within 10 cm of the shaft centre plane.
    centre = inside & (np.abs(survey.local[~survey.enamel, 0][j]) < 0.10)
    result = {}
    for period, window in [("all", inside), ("held", reserved), ("centre", centre)]:
        for light, support in [("lit", bright), ("shade", shade)]:
            use = window & support
            if not np.any(use):
                raise ValueError(f"No {light} samples in {period}")
            result[period + " " + light] = (t[use], j[use])
    return result


def report(label, data, source, support):
    print(label)
    for name, (t, j) in support.items():
        y, detail, dy, dx = data[t, j].T
        dt = np.abs(detail - data[t - 1, j, 1])
        print(
            f"{name:12}  n {len(t):6d}  Y {y.mean():6.2f}  MAE {np.abs(y - source[t, j]).mean():5.2f}"
            f"  four-pixel vertical/horizontal {dy.mean():4.2f}/{dx.mean():4.2f}"
            f"  detail change mean/median {dt.mean():4.2f}/{np.median(dt):4.2f}"
        )


def measure(probe, reference, rendered):
    survey = sunlight.Survey(probe)
    lookup = survey.lookup[:, ~survey.enamel]
    pilot = sample(reference, 118, lookup)
    source = pilot[:, :, 0]
    support = groups(survey, source)
    report("pilot", pilot, source, support)
    for path in rendered:
        report(path, sample(path, 0, lookup), source, support)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("rendered", type=Path, nargs="+")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    args = parser.parse_args()
    measure(args.probe, args.reference, args.rendered)
