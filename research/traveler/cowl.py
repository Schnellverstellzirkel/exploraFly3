"""Check the shape of the upper cowl with moving propeller shadows.

Use the same survey-receivers executable and classes.bin for both renders.
See cowl.md for the baseline, exposures and limitations.
"""

import argparse
import subprocess
from io import BytesIO
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import compare, sunlight


def range_scan(survey, points, t, j, pulse):
    """Locate a receiver along its bearing, keeping the observations fixed."""
    axis = np.column_stack((survey.right, survey.up, -survey.axis))
    ray = (points / points[:, 1:2]) @ axis
    old = survey.local

    def pool(x):
        return np.bincount(j, weights=x, minlength=len(points))

    y = pulse.clip(0, 70)
    energy = pool(y * y)
    count = pool(y > 15)
    shifts = np.arange(-33, 34) * .01
    scores = []
    try:
        for delta in shifts:
            survey.local = old + delta * ray
            h = survey.coverage([-.34, .90, .39], t, j)
            scores.append(pool(y * h) / np.sqrt(np.maximum(1., pool(h * h) * energy)))
    finally:
        survey.local = old

    best = shifts[np.argmax(scores, axis=0)]
    usable = (np.max(scores, axis=0) > .53) & (count > 7) & (abs(best) < .31)
    for x in [-.20, -.10, 0., .10, .20, .30]:
        select = usable & (abs(old[:, 0] - x) < .05)
        if select.any():
            mm = np.percentile(1000 * best[select], [25, 50, 75])
            print(f"  lateral {x:+.2f} m   n {select.sum():3d}   depth mm {mm.round(1)}")


def pulse_test(args):
    tool = args.probe
    survey = sunlight.Survey(tool, meter=args.meter)
    pilot = survey.sample(args.pilot, 118)
    t, j, held = sunlight.samples(survey, pilot)
    fit = survey.enamel[j] & ~held
    check = survey.enamel[j] & held

    if args.scan:
        points = np.loadtxt(BytesIO(subprocess.check_output([tool])), skiprows=4)[:, 1:]
        # The control render gives the attainable accuracy of the scan
        # on the very mesh used to project its source sample locations.
        for path, movie in [(args.pilot, pilot), (args.movies[0], survey.sample(args.movies[0], 0))]:
            print(path, "range scan")
            response = sunlight.pulse(movie)
            range_scan(survey, points, t[fit], j[fit], response[t[fit], j[fit]])

    t, j = t[check], j[check]
    lateral = survey.local[j, 0]
    p = sunlight.pulse(pilot)[t, j]
    previous = None
    for path in args.movies:
        y = survey.sample(path, 0)
        q = sunlight.pulse(y)[t, j]
        print(path, "held")
        for label, valid in (
            ("all", j >= 0),
            ("port", lateral < -.11),
            ("centre", (lateral >= -.11) & (lateral < .15)),
            ("starboard", lateral >= .15),
        ):
            events = valid & (p > 20)
            detections = valid & (q > 15)
            error = np.abs(y[t[valid], j[valid]] - pilot[t[valid], j[valid]])
            print(
                f"  {label} {valid.sum()}  Y MAE {error.mean():.3f}  "
                f"pulse MAE {np.mean(abs(q[valid] - p[valid])):.3f}  "
                f"r {np.corrcoef(q[valid], p[valid])[0, 1]:.3f}  "
                f"recovered {np.mean(q[events] > 15):.1%}  "
                f"weak matches {np.mean(p[detections] < 5):.1%}  "
                f"mean drop {p[events].mean():.1f} vs {q[events].mean():.1f}"
            )
            if previous is not None:
                # A mirror crossing can occur when the ordinary solar
                # shadow is absent. Compare adjacent variants on those
                # quiet observations before the additional reflection.
                quiet = valid & (abs(previous) < 5)
                observed = p[quiet]
                delta = (q - previous)[quiet]
                if delta.std() > 0 and observed.std() > 0:
                    print(
                        f"    quiet {quiet.sum()}  pilot vs change "
                        f"r {np.corrcoef(observed, delta)[0, 1]:.3f}  "
                        f"MAE {abs(observed - previous[quiet]).mean():.3f} "
                        f"to {abs(observed - q[quiet]).mean():.3f}"
                    )
        previous = q


def region_test(args):
    # The audit assigns 4 x 4 cells. Keep all 16 native RGB samples in
    # every accepted cell in the lower 400 rows, including edge cells.
    masks = [compare.support(135), compare.support(0)]
    labels = np.memmap(args.labels, "u1", "r", shape=(compare.FRAMES, 270, 480))
    ref = compare.film(args.pilot, 118)
    films = [compare.film(path, 0) for path in args.movies]
    parts = {9: "cowling", 17: "joint"}
    result = np.zeros((len(films), len(parts), 2, 4))
    for i, (frame, *rendered) in enumerate(zip(ref, *films, strict=True)):
        region = cv.resize(labels[i, 170:] % 20, (1920, 400), interpolation=cv.INTER_NEAREST)
        support = masks[i < 135][680:] > 0
        for j, part in enumerate(parts):
            valid = (region == part) & support
            for k, image in enumerate(rendered):
                d = cv.absdiff(frame[680:], image[680:])[valid].astype("float32")
                result[k, j, int(i // 30 % 3 == 1)] += (
                    len(d), d.sum() / 3, (d * d).sum() / 3, (d.max(1) <= 16).sum()
                )
    for path, totals in zip(args.movies, result):
        print(path, "fixed mask")
        for part, split in zip(parts.values(), totals):
            for label, row in (("held", split[1]), ("all", split.sum(0))):
                n, mae, sq, within = row
                print(
                    f"  {part} {label} {n:.0f} px  RGB MAE {mae/n:.3f}  "
                    f"RMS {(sq/n)**.5:.3f}  within 16 {within/n:.2%}"
                )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pilot", type=Path)
    parser.add_argument("movies", type=Path, nargs="+")
    parser.add_argument("--meter", type=Path, help="traveler-timing log for a variable shutter")
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--labels", type=Path)
    parser.add_argument("--scan", action="store_true")
    options = parser.parse_args()
    cv.setNumThreads(1)
    pulse_test(options)
    if options.labels:
        region_test(options)
