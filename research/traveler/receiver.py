"""Measure the portable receiver on the Traveler's instrument cover.

Run as python3 -m research.traveler.receiver pilot.mp4 before.mp4 after.mp4
with build/survey-receivers from the sunlight experiment.
"""

import argparse
from pathlib import Path

import numpy as np

from research.traveler import cabin, sunlight


def rays(x, y, depth):
    p = cabin.unproject(np.column_stack(np.broadcast_arrays(x, y, depth)))
    return p[:, [0, 2, 1]] * [1, 1, -1]


def fit_points():
    # Search for a repeatable shadow on rays across the visible side.
    # Preserve the measured pose, shaft and field light in all trials.
    x, y = np.meshgrid(np.arange(1744, 1810, 20), np.arange(892, 937, 8))
    z = np.arange(0.80, 1.251, 0.01)
    return z, rays(
        np.repeat(x.ravel(), len(z)), np.repeat(y.ravel(), len(z)), np.tile(z, x.size)
    )


def depth_check(survey, source, z):
    neighbour = np.minimum(np.roll(source, 1, 0), np.roll(source, -1, 0))
    t, j = np.nonzero((source > 24) & (neighbour > 50))
    inside = (t % 30 > 0) & (t % 30 < 29)
    t, j = t[inside], j[inside]
    c = survey.coverage([-0.34, 0.90, 0.39], t, j)
    p = sunlight.pulse(source)[t, j].clip(0, 100)
    split = t // 30 % 3 == 1
    for name, q in [("train", ~split), ("check", split)]:

        def total(a, q=q):
            return np.bincount(j[q], weights=a[q], minlength=source.shape[1]).reshape(
                -1, len(z)
            )

        # Cosine similarity profiles out one positive pulse amplitude.
        power = total(c * c)
        score = total(c * p) / np.sqrt(np.maximum(1e-10, power * total(p * p)))
        score[power < 1] = 0
        best = score.argmax(axis=1)
        good = score.max(axis=1) > 0.45
        values = z[best].reshape(-1, 4)
        values[~good.reshape(-1, 4)] = np.nan
        print(
            name,
            "depth medians in metres, port to face",
            np.nanmedian(values, axis=0).round(3),
            f"{good.sum()} of {len(good)} rays above .45",
        )


def sample_points():
    # Keep the same approximate moving support for both renders. Regions
    # are bearings in the reference head pose. They include silhouettes.
    areas = {
        "housing": (1678, 1918, 863, 960),
        "aerial": (1832, 1904, 768, 878),
        "side": (1734, 1818, 889, 947),
        "face": (1830, 1911, 888, 950),
        "lead": (1680, 1758, 911, 948),
        "base": (1740, 1870, 945, 959),
    }
    out = []
    sections = {}
    offset = 0
    for name, (x0, x1, y0, y1) in areas.items():
        y, x = np.mgrid[y0:y1:4, x0:x1:4].reshape(2, -1)
        # Intersect the reference rays with the side-wall plane, bounded
        # by the front and back faces. The aerial stands on its own base.
        r = rays(x, y, 1.0)
        n = [0.989774, 0.141833, -0.015216]
        depth = np.clip(np.dot([0.47825, 0.98265, -0.21658], n) / (r @ n), 0.895, 0.983)
        if name == "aerial":
            depth[:] = 0.96
        out.append(r * depth[:, None])
        sections[name] = slice(offset, offset + len(x))
        offset += len(x)
    return np.vstack(out), sections


def check(label, source, movie, groups):
    ref = sunlight.pulse(source)
    rendered = sunlight.pulse(movie)
    error = movie - source
    change = error - np.roll(error, 1, 0)
    usable = (source > 0) & (np.roll(source, -1, 0) > 0) & (np.roll(source, 1, 0) > 0)
    usable[[0, -1]] = False
    print(label)
    for name, region in groups.items():
        for period in ["all", "other"]:
            use = usable[:, region].copy()
            # Exclude both material checks at 130–133 and 135–138 s, and
            # their immediate neighbours so pulses cannot cross boundaries.
            if period == "other":
                for start in [12, 17]:
                    use[start * 30 - 1 : (start + 3) * 30 + 1] = False
            target = ref[:, region][use]
            actual = rendered[:, region][use]
            events = target > 25
            print(
                f"{name:8} {period:5} n {use.sum():6d}  Y MAE {np.abs(error[:, region][use]).mean():5.2f}"
                f"  change {np.abs(change[:, region][use]).mean():4.2f}"
                f"  pulse r {np.corrcoef(actual, target)[0, 1]:.3f}"
                f"  events {events.sum():4d}  recovered {np.mean(actual[events] > 15):.1%}"
            )


def run(probe, reference, movies):
    z, fit = fit_points()
    points, groups = sample_points()
    survey = sunlight.Survey(probe, np.vstack((fit, points)))
    source = survey.sample(reference, 118)
    depth_check(survey, source[:, : len(fit)], z)
    for path in movies:
        check(
            path, source[:, len(fit) :], survey.sample(path, 0)[:, len(fit) :], groups
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("movies", type=Path, nargs="*")
    parser.add_argument("--probe", type=Path, default=Path("build/survey-receivers"))
    args = parser.parse_args()
    run(args.probe, args.reference, args.movies)
