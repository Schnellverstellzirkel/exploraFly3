"""Measure AA-5 seal colour, crest relief and aperture motion.

Run as python3 -m research.traveler.bond source.mp4 before.mp4 after.mp4
An export may also be eleven clip{second}.mp4 files as in sightscore.py.
"""

import argparse
import subprocess
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.ndimage import gaussian_filter1d

from research.traveler import compare, contours, eye_survey, screen

LUMA = np.array([0.0722, 0.7152, 0.2126], "f")
STATIONS = np.arange(3, 83) / 5
AXIS = np.arange(-23, 24)
SECTIONS = {
    "post": (0.6, 3.8),
    "bend": (3.8, 6.8),
    "bow": (6.8, 10.6),
    "crown": (10.6, 14.4),
    "rail": (14.4, 16.6),
    "all": (0.6, 16.6),
}


def export(path):
    if path.is_file():
        yield from compare.film(path, 0)
        return
    for start in range(0, 31, 3):
        file = path / f"clip{start}.mp4"
        count = 30 * min(3, 31 - start)
        warm = 6 if start else 0
        args = [
            "ffmpeg",
            "-v",
            "error",
            "-threads",
            "1",
            "-i",
            str(file),
            "-an",
            "-filter_threads",
            "1",
            "-pix_fmt",
            "bgr24",
            "-threads",
            "1",
            "-f",
            "rawvideo",
            "-",
        ]
        with subprocess.Popen(args, stdout=subprocess.PIPE) as stream:
            for i in range(warm + count):
                raw = stream.stdout.read(1920 * 1080 * 3)
                if len(raw) != 1920 * 1080 * 3:
                    raise ValueError(f"Incomplete {file}")
                if i >= warm:
                    yield np.frombuffer(raw, "u1").reshape(1080, 1920, 3)
            if stream.stdout.read(1) or stream.wait():
                raise ValueError(f"Invalid {file}")


def survey(track):
    # Keep both supports fixed on the former mesh for every film. The
    # positive normal points from the bond into the windshield opening.
    seed = np.fromfile(track, "<f4").astype(float).reshape(compare.FRAMES, 16)
    knots = dict(eye_survey.sections("engine/traveler_sections.inc"))
    a, b = [screen.spline(knots[name], STATIONS) for name in ("seal", "flange")]
    p = eye_survey.project(seed, a)
    n = np.gradient(p, axis=1)[..., ::-1] * [-1, 1]
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    pixels = p[..., None, :] + AXIS[:, None] * n[..., None, :]
    # Native pixels at the five intermediate rings of the old six-chord
    # arch, leaving a ring's width clear of both contrast boundaries.
    center = []
    for v in np.arange(1, 6) / 6:
        x = a + v * (b - a) - [0.0, 0.0, 0.016 * v * (1.0 - v)]
        center.append(eye_survey.project(seed, x))
    probes = np.concatenate(
        (np.stack(center, axis=2), pixels[:, :, abs(AXIS) <= 4]), axis=2
    )
    # Sensitivity to extending the edge along the seat, px per mm.
    step = (a - b) / np.linalg.norm(a - b, axis=1, keepdims=True)
    scale = ((eye_survey.project(seed, a + 0.0001 * step) - p) * n).sum(axis=-1) * 10
    return probes, pixels, scale


def samples(film, probes, pixels):
    support = [compare.support(k) for k in (135, 0)]
    rgb, profiles = [], []
    for i, (frame, xy, lines) in enumerate(zip(film, probes, pixels, strict=True)):
        mask = support[i < 135]
        # Absolute error always uses the same native pixels without any
        # interpolation. Exclude out-of-frame and title-card coordinates.
        x, y = np.floor(xy).astype(int).transpose(2, 0, 1)
        keep = (x >= 0) & (x < 1920) & (y >= 0) & (y < 1080)
        x, y = x.clip(0, 1919), y.clip(0, 1079)
        rgb.append(
            np.where((keep & (mask[y, x] != 0))[..., None], frame[y, x], np.nan).astype(
                "f"
            )
        )
        # Only the subpixel contour estimate needs interpolated samples.
        grid = (lines - 0.5).astype("f")
        valid = cv.remap(mask, grid, None, cv.INTER_LINEAR).min(axis=1) == 255
        profile = cv.remap(frame, grid, None, cv.INTER_LINEAR) @ LUMA
        profiles.append(np.where(valid[:, None], profile, 0.0))
    y = np.stack(profiles)
    response = gaussian_filter1d(y, 1.4, order=1, axis=-1) * np.exp(
        -0.4 * (AXIS / 13.0) ** 2
    )
    edge, slope = contours.peak(response, AXIS[0])
    return np.stack(rgb), np.where((slope > 5) & (abs(edge) < 15), edge, np.nan)


def report(real, game, scale):
    diff = game[0] - real[0]
    shift = real[1] - game[1]

    # Across the first crest, valley and second crest of the seal.
    def relief(data):
        y = data[0][:, :, 1:4] @ LUMA
        return (y[:, :, 0] + y[:, :, 2]) * 0.5 - y[:, :, 1]

    change = relief(game) - relief(real)
    hold = (np.arange(compare.FRAMES) // 30) % 3 == 1
    print(
        "sample  section  core MAE/RMS   edge MAE/RMS   relief MAE   shift p50/p90 px  seat mm  N"
    )
    for split, frames in [("fit", ~hold), ("check", hold), ("all", np.ones_like(hold))]:
        for name, (lo, hi) in SECTIONS.items():
            if name != "all" and split != "check":
                continue
            k = frames[:, None] & (STATIONS >= lo) & (STATIONS < hi)

            def metrics(values):
                return f"{np.nanmean(abs(values)):6.3f} {np.sqrt(np.nanmean(values**2)):6.3f}"

            p50, p90 = np.nanpercentile(abs(shift[k]), [50, 90])
            dx = np.nanmedian((shift / scale)[k])
            print(
                f"{split:6}  {name:7} {metrics(diff[k][:, :5])}  {metrics(diff[k][:, 5:])} "
                f"{np.nanmean(abs(change[k])):9.3f} {p50:9.3f} {p90:7.3f}    {dx:6.3f} "
                f"{np.isfinite(shift[k]).sum():6d}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("movies", type=Path, nargs="+")
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    args = parser.parse_args()
    cv.setNumThreads(1)
    probes, pixels, scale = survey(args.track)
    real = samples(compare.film(args.source, 118), probes, pixels)
    for movie in args.movies:
        print(movie)
        report(real, samples(export(movie), probes, pixels), scale)
