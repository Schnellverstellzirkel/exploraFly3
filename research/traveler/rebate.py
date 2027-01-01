"""Check the shape and moving highlights of the AA-5 port window retainer.

Run as python3 -m research.traveler.rebate source.mp4 before.mp4 after.mp4
"""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np

from research.traveler import bond, compare, eye_survey, glaze, screen

RINGS = np.arange(120, 575) / 50
PIXELS = np.arange(61)
ZONES = {
    "post": (2.4, 5.6),
    "curve": (5.6, 6.9),
    "bend": (6.9, 9.1),
    "arch": (9.1, 11.5),
    "all": (2.4, 11.5),
}


def chart(track, sections=Path("engine/traveler_sections.inc")):
    seed = np.fromfile(track, "<f4").astype(float).reshape(compare.FRAMES, 16)

    def project(p):
        return eye_survey.project(seed, p[..., [0, 2, 1]] * [1, -1, 1])

    # Use the same opening in both films. The lower edge below station
    # four follows the original survey. Include the folded lip above it.
    bottom = screen.spline(screen.section("side", sections), RINGS[RINGS < 4])
    a = project(np.vstack((bottom, glaze.rail(sections)[:750:2])))
    b = project(screen.spline(screen.section("trim", sections)[:13], RINGS))
    n = np.gradient(a, axis=1)[..., ::-1] * [-1, 1]
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return a, n, ((b - a) * n).sum(axis=-1)


def score(i, source, game, centre, normal, width, support):
    # All colour scores use common native pixels from the opening towards
    # the liner. A station's weight increases with its projected width.
    points = centre[i, :, None] + normal[i, :, None] * PIXELS[:, None]
    x, y = np.floor(points).astype(int).transpose(2, 0, 1)
    valid = (
        (x >= 0) & (x < 1920) & (y >= 0) & (y < 1080) & (PIXELS <= width[i, :, None])
    )
    x, y = x.clip(0, 1919), y.clip(0, 1079)
    valid &= support[i < 135][y, x] != 0
    a, b = [image[y, x].astype("f") for image in (source, game)]
    d = a - b
    # The first five pixels behind the clear edge include both the
    # turned metal and the shadow from the seal as the sun moves.
    k = slice(1, 6)
    light = [rgb[:, k] @ bond.LUMA for rgb in (a, b)]
    out = []
    for lo, hi in ZONES.values():
        zone = (RINGS >= lo) & (RINGS < hi)
        err = d[valid & zone[:, None]]
        keep = valid[:, k] & zone[:, None]
        value = [np.sum(level[keep]) for level in light]
        out.append([err.size, abs(err).sum(), np.sum(err * err), keep.sum(), *value])
    return np.array(out, float)


def report(results):
    check = (np.arange(compare.FRAMES) // 30) % 3 == 1
    print("sample   zone     native RGB MAE / RMS    glint Y' MAE, correlation, N")
    for label, selection in [
        ("fit", ~check),
        ("check", check),
        ("all", check | ~check),
    ]:
        for j, (name, (lo, hi)) in enumerate(ZONES.items()):
            if label == "fit" and name != "all":
                continue
            n, mae, mse, count, a, b = results[selection, j].T
            # Keep profiles with at least half the strip in frame.
            m = count >= 2.5 * np.count_nonzero((RINGS >= lo) & (RINGS < hi))
            y, z = a[m] / count[m], b[m] / count[m]
            print(
                f"{label:8} {name:7} {mae.sum() / n.sum():8.3f} {np.sqrt(mse.sum() / n.sum()):8.3f}"
                f" {abs(y - z).mean():13.3f} {np.corrcoef(y, z)[0, 1]:9.3f} {m.sum():5}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("movies", type=Path, nargs="+")
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    parser.add_argument("--sections", type=Path, default=Path("engine/traveler_sections.inc"))
    args = parser.parse_args()
    cv.setNumThreads(1)
    plan = chart(args.track, args.sections)
    masks = [compare.support(k) for k in (135, 0)]
    for movie in args.movies:
        print(movie)
        pair = zip(compare.film(args.source, 118), bond.export(movie), strict=True)
        report(
            np.stack([score(i, a, b, *plan, masks) for i, (a, b) in enumerate(pair)])
        )
