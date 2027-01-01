"""Reconstruct rigid details of the overhead latch from the native landing clip."""

import argparse
import csv
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

from research.traveler import cabin

# Source bearings in the 541 x 338 crop starting at (1379, 0), 146.5 seconds.
REFERENCE = 855
ORIGIN = np.array([1379, 0])
DETAILS = {
    "railLB": (51, 264),
    "housingLB": (48, 223),
    "housingSide": (65, 153),
    "railM": (92, 267),
    "lipLT": (166, 262),
    "lipLB": (175, 283),
    "lipInset": (228, 253),
    "catchL": (236, 217),
    "catchR": (291, 208),
    "lipRB": (386, 245),
    "lipRT": (388, 227),
    "bowJ": (335, 266),
    "thumbLT": (383, 140),
    "thumbRoot": (397, 207),
    "thumbLB": (429, 240),
    "thumbRB": (507, 182),
    "thumbRT": (506, 112),
    "redT": (431, 93),
    "decal": (314, 82),
    "screw": (213, 102),
    "bowQ": (367, 277),
    "outerL": (33, 202),
    "rubber": (321, 261),
    "farBrace": (356, 276),
    "return": (385, 283),
    "lipUpper": (363, 185),
    "decalLB": (274, 97),
}
# fmt: off
VIEWS = (
    0, 24, 51, 60, 78, 101, 129, 150, 175, 180, 192, 218, 302, 332, 629, 672, 687,
    706, 716, 723, 734, 746, 761, 774, 784, 800, 807, 819, 828, 834, 841, 848, 852,
    855, 858, 861, 868, 875, 880, 899, 906, 915, 929,
)
# fmt: on


def match(area, template):
    scores = cv.matchTemplate(area, template, cv.TM_CCOEFF_NORMED)
    y, x = np.unravel_index(scores.argmax(), scores.shape)
    if min(y, x, scores.shape[0] - 1 - y, scores.shape[1] - 1 - x) < 1:
        return None
    if scores[y, x] < 0.64:
        return None

    def peak(s):
        return 0.5 * (s[0] - s[2]) / (s[0] + s[2] - 2.0 * s[1] + 1e-12)

    dx = x + peak(scores[y, x - 1 : x + 2]) - (scores.shape[1] - 1) / 2
    dy = y + peak(scores[y - 1 : y + 2, x]) - (scores.shape[0] - 1) / 2
    return dx, dy, scores[y, x]


def survey(movie, track):
    t = np.fromfile(track, "<f4").astype(float).reshape(cabin.N, 16)
    # Forward in the cabin is depth in the camera. The two vertical axes oppose.
    rotation = Rotation.from_rotvec(t[:, 6:9]).as_matrix() @ np.array(
        [[1, 0, 0], [0, 0, -1], [0, 1, 0]]
    )
    shift = t[:, 9:12]
    eye = -np.einsum("ij,i->j", rotation[REFERENCE], shift[REFERENCE])

    def plane(xy):
        # Coarse depth only for registration. The solve below frees all three axes.
        xy = np.atleast_2d(xy) + ORIGIN
        unit_depth = cabin.unproject(np.column_stack((xy, np.ones(len(xy)))))
        rays = (unit_depth - shift[REFERENCE]) @ rotation[REFERENCE] - eye
        return eye + rays * ((0.525 - eye[1]) / rays[:, 1:2])

    def project(i, p):
        return cabin.image(np.atleast_2d(p @ rotation[i].T + shift[i]))

    def triangulate(initial, obs):
        indices = obs[:, 0].astype(int)

        def residual(p):
            view = np.einsum("nij,j->ni", rotation[indices], p) + shift[indices]
            return cabin.image(view) - obs[:, 1:3]

        result = least_squares(
            lambda p: (residual(p) * obs[:, 3:]).ravel(),
            initial,
            loss="soft_l1",
            f_scale=0.6,
        )
        return result.x, np.linalg.norm(residual(result.x), axis=1)

    corners = np.float32([[0, 0], [541, 0], [541, 338], [0, 338]])
    surface = plane(corners)
    views = {}
    source = cv.VideoCapture(str(movie), cv.CAP_FFMPEG, [cv.CAP_PROP_N_THREADS, 1])
    try:
        if not source.isOpened() or source.get(cv.CAP_PROP_FPS) != 30:
            raise ValueError(f"Expected a 30 Hz recording in {movie}")
        source.set(cv.CAP_PROP_POS_FRAMES, 118 * 30)
        for i in range(cabin.N):
            if not source.grab():
                raise ValueError(f"Missing frame {i}")
            if i not in VIEWS:
                continue
            ok, frame = source.retrieve()
            if not ok or frame.shape != (1080, 1920, 3):
                raise ValueError("Expected the native 1080p30 pilot recording")
            targets = project(i, surface) - [1160, 0]
            transform = cv.getPerspectiveTransform(corners, targets.astype("f"))
            crop = cv.warpPerspective(
                frame[:390, 1160:],
                transform,
                (541, 338),
                flags=cv.WARP_INVERSE_MAP | cv.INTER_CUBIC,
            )
            views[i] = cv.cvtColor(crop, cv.COLOR_BGR2GRAY)
    finally:
        source.release()

    for name, (x, y) in DETAILS.items():
        points = []
        r = min(14, y - 11, 530 - x)
        template = views[REFERENCE][y - r : y + r + 1, x - r : x + r + 1]
        for i, crop in views.items():
            area = crop[y - r - 10 : y + r + 11, x - r - 10 : x + r + 11]
            if area.min() < 3:
                continue
            found = match(area, template)
            if found:
                dx, dy, score = found
                u, v = project(i, plane([x + dx, y + dy]))[0]
                points.append([i, u, v, score])
        if len(points) < 3:
            continue
        obs = np.array(points)
        result, error = triangulate(plane([x, y])[0], obs)
        print(
            name,
            len(points),
            np.round(1000 * result, 1),
            np.percentile(error, [50, 90]).round(2),
        )
        for (i, u, v, score), e in zip(points, error):
            yield [name, int(i), *np.round([u, v, score, *result, e], 6)]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("movie", type=Path)
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    rows = list(survey(args.movie, args.track))
    if args.csv:
        with args.csv.open("w", newline="") as output:
            writer = csv.writer(output)
            writer.writerow(
                [
                    "part",
                    "frame",
                    "observed_u",
                    "observed_v",
                    "ncc",
                    "fitted_x",
                    "fitted_y",
                    "fitted_z",
                    "error_px",
                ]
            )
            writer.writerows(rows)
