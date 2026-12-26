"""Independent AP 4288N scan landmarks measured manually, in pixels.

Only sampled positions are used. No image is read or altered.
Record format is feature, estimated position on the mesh in metres (xyz),
corresponding visual centre in the scan (column, row).
"""

import numpy as np
from scipy.optimize import least_squares


# Section 6, chapter 6, p. 2, Fig. 1. Page rendered at 1016 x 1440.
FRONT = [
    ("loop.R",     ( .087, -.429, 1.584), (424, 125)),
    ("loop.L",     (-.087, -.429, 1.584), (526, 118)),
    ("shackle",    (    0, -.600, 1.598), (499,  93)),
    ("pad.R",      ( .0975, -.421, 1.490), (414, 180)),
    ("pad.L",      (-.0975, -.421, 1.490), (532, 180)),
    ("pad.lower",  (    0, -.421, 1.407), (471, 221)),
    ("anchor.R",   ( .145, -.439, 1.328), (387, 239)),
    ("anchor.L",   (-.145, -.439, 1.328), (556, 245)),
    ("guard.R",    ( .210,  .027,  .882), (290, 494)),
    ("guard.L",    (-.210,  .027,  .882), (546, 510)),
    ("pack.top",   (    0, -.015,  .724), (422, 555)),
    ("pack.base",  (    0, -.002,  .618), (413, 620)),
    ("lever",      ( .214,  .062,  .775), (263, 568)),
    ("rail base",  (    0, -.383,  .529), (448, 714)),
]

# Section 6, chapter 3, p. 6, Fig. 7. Page rendered at 931 x 1320.
SIDE = [
    ("clamp.top",      (.106, -.450, 1.584), (596,  708)),
    ("clamp.rear",     (.106, -.608, 1.564), (427,  745)),
    ("shackle",        (   0, -.600, 1.598), (423,  683)),
    ("pin",            (.107, -.434, 1.548), (595,  741)),
    ("loop",           (   0, -.389, 1.576), (695,  727)),
    ("warning",        (.106, -.521, 1.519), (510,  767)),
    ("side.lower",     (.105, -.423, 1.398), (660,  876)),
    ("rail.rear",      (.112, -.578, 1.465), (444,  855)),
    ("rail.front",     (.112, -.440, 1.418), (621,  892)),
    ("barostat.crown", (.132, -.630, 1.550), (376,  735)),
    ("barostat.dial",  (.132, -.606, 1.461), (421,  833)),
    ("barostat.lower", (.132, -.604, 1.378), (438,  910)),
    ("plunger",        (.119, -.555, 1.335), (493,  963)),
    ("pin.lower",      (.083, -.578, 1.270), (476, 1047)),
    ("pad.upper",      (.094, -.422, 1.543), (665,  749)),
    ("pad.face",       (.018, -.392, 1.490), (689,  805)),
    ("pad.lower",      (.094, -.422, 1.437), (675,  849)),
    ("hinge",          (.172, -.439, 1.328), (648,  916)),
]


def project(params, points):
    """Match the axes and forward depth in engine/camera.hpp and space.hpp."""
    heading, pitch, bank, cx, cy, scale, inverse_distance = params
    s, t, r = np.sin(np.deg2rad([heading, pitch, bank]))
    c, z, q = np.cos(np.deg2rad([heading, pitch, bank]))
    right, up = np.array([c, -s, 0.]), np.array([-s*t, -c*t, z])
    forward = np.array([s*z, c*z, t])
    xy = points @ np.array([right*q - up*r, -up*q - right*r]).T
    return (cx, cy) + xy * scale / (1 + (points @ forward[:, None]) * inverse_distance)


def calibrate(name, markers, centre, guess, bounds):
    p = np.array([world for _, world, _ in markers]) - centre
    truth = np.array([screen for _, _, screen in markers])

    def residual(a):
        return project(a, p) - truth

    # Seven free parameters for each plate. Report both the fit and the
    # prediction for each marker when only the other markers guide the fit.
    def fit(keep):
        solution = least_squares(lambda a: residual(a)[keep].ravel(), guess,
                                 loss="soft_l1", f_scale=12, bounds=bounds)
        if not solution.success:
            raise RuntimeError(solution.message)
        return solution.x

    indices = np.arange(len(p))
    pose = fit(indices)
    delta = residual(pose)
    held = np.array([residual(fit(indices != i))[i] for i in indices])
    print(name, "pose", np.round(pose, 5))
    print("FoV for 960 px", np.rad2deg(2 * np.arctan(480 * pose[-1] / pose[-2])))
    for label, errors in [("in-sample", delta), ("leave-one-out", held)]:
        d = np.linalg.norm(errors, axis=1)
        print(f"{label} median {np.median(d):.2f} px, RMS {np.sqrt(np.mean(d*d)):.2f} px")
    for (marker, _, _), error, prediction in zip(markers, delta, held):
        print(f"{marker:16s} dx {error[0]:6.1f} dy {error[1]:6.1f} "
              f"held out {np.linalg.norm(prediction):6.1f} px")


if __name__ == "__main__":
    calibrate("Front", FRONT, (0, -.320, 1.),
              [163, -14., -3, 450, 412, 580, .25],
              ([145, -32, -12, 345, 340, 400, .02], [180, 8, 12, 535, 495, 825, .4]))
    calibrate("Side", SIDE, (0, -.50, 1.49),
              [-90, -3., -14, 520, 809, 1060, .25],
              ([-128, -28, -42, 380, 698, 770, .02], [-51, 28, 12, 655, 902, 1700, 1.5]))
