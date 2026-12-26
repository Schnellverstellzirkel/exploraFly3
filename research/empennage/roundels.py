"""Measure underwing markings. Read two original photos, write numbers only.

Pass the 952 x 960 combined VZ749 profile/formation and 648 x 564 WN334
underside images. The VZ749 measurement uses only the formation photograph.
"""
import sys
import numpy as np
from PIL import Image
from scipy.interpolate import PchipInterpolator
from scipy.optimize import least_squares
from scipy.special import expit
import registration as reg


formation = reg.View(reg.axes(-71., 10.), np.array([476., 694.]), (128., -37.), 62., 4.)
landmarks = np.array([
    [0, 5.75, 0, 917, 689], [0, 4.715, 0, 853, 687],
    [0, -5.854, 3.275, 280, 451], [0, -6.11, 2.52, 260, 508],
    [0, -7.09, .31, 192, 628], [0, -5.503, -.565, 293, 674],
    [0, -7.02, -.40, 202, 655], [3.063, -6.13, .669, 284, 542],
    [6.7056, .212, -.255, 822, 579], [2.65, 1.34, -.55, 750, 689],
    [2.65, -1.41, -.61, 602, 672], [0, .064, 1.782, 598, 576],
    [.98, -1.047, -.125, 587, 669], [.57, -1.78, .322, 523, 633],
])

# Restrict the loft in engine/foil.cpp to the neighbourhood of the roundels.
# Its interior slope rule is PCHIP. The ring never reaches an endpoint.
wing = np.array([
    [2.65, 1.40, -1.47, -.573], [3.82, 1.26, -1.323, -.467],
    [4.67, 1.15, -1.15, -.402], [5.60, 1.03, -.925, -.325],
    [6.06, .967, -.74, -.294], [6.40, .849, -.504, -.276],
])
loft = PchipInterpolator(wing[:, 0], wing[:, 1:])


def section(x, y):
    leading, trailing, level = loft(abs(x)).T
    chord = (leading - trailing) * .9576
    f = np.clip(((leading + trailing + chord) * .5 - y) / chord, 0., 1.)
    t = abs(x) / 6.7056
    ht = 5 * (.155 - .059 * t) * (
        .2969 * np.sqrt(f) + f * (-.126 + f * (-.3516 + f * (.2843 - .1036 * f))))
    z = level + chord * (-ht + 4 * (.018 - .009 * t) * f * (1. - f)
                         + (.3 - f) * np.tan(np.radians(2.5 - 2 * t * t)))
    return np.c_[x, y, z]


def ellipse(x, y, p):
    x0, y0, a, b, theta = p[:5]
    c, s = np.cos(theta), np.sin(theta)
    u, v = x - x0, y - y0
    return np.hypot((c * u + s * v) / a, (-s * u + c * v) / b)


def ink(image, guess):
    # Joint intensity fit to the 1:2:3 rings with a soft transition. Account
    # for the surrounding airframe, unknown film response and scan blur.
    y, x = np.indices(image.shape)
    keep = ellipse(x, y, guess) < 1.17
    x, y, gray = x[keep], y[keep], image[keep]

    def error(p):
        r = ellipse(x, y, p)
        base, blue, white, red, blur = p[5:]
        return (base + (blue - base) * expit((1. - r) / blur)
                + (white - blue) * expit((2. / 3. - r) / blur)
                + (red - white) * expit((1. / 3. - r) / blur) - gray)

    result = least_squares(error, np.r_[guess, 170., 50., 235., 135., .04],
                           bounds=([-np.inf] * 5 + [0.] * 4 + [.001],
                                   [np.inf] * 5 + [255.] * 4 + [.15]),
                           loss='soft_l1', f_scale=12., max_nfev=100)
    return result.x[:5]


def measure(params, view, mark, side):
    # Radius in the model's x-y chart. Each point on the circumference is
    # projected from its own altitude on the curved, swept underside.
    t = np.arange(128) * 2 * np.pi / 128.

    def error(q):
        x, y, radius = q
        ring = section(x + radius * np.cos(t), y + radius * np.sin(t))
        u, v = reg.project(params, ring, view).T
        return (ellipse(u, v, mark) - 1.) * mark[2]

    result = least_squares(error, [side * 4.9, .05, .4572])
    return result.x, np.sqrt(np.mean(result.fun ** 2))


def pixels(path, size):
    with Image.open(path) as image:
        if image.size != size:
            raise ValueError(f"{path} expected {size} pixels")
        gray = np.asarray(image)
        return gray if gray.ndim == 2 else gray[:, :, 0]


def report(name, image, view, anchors, marks):
    p = reg.fit(anchors, view)
    print(f"{name} anchor RMSE {reg.rms(reg.project(p, anchors, view) - anchors[:, 3:]):.2f} px")
    other = [reg.fit(np.delete(anchors, i, 0), view, p) for i in range(len(anchors))]
    for side, seed in marks:
        mark = ink(image, seed)
        (x, y, r), rms = measure(p, view, mark, side)
        diameters = [2 * measure(q, view, mark, side)[0][2] / .0254 for q in other]
        print(f"  semiaxes {mark[2]:.2f}, {mark[3]:.2f} px, centre {x:+.3f}, {y:+.3f} m")
        print(f"  diameter {2 * r / .0254:.2f} in, radius {r:.4f} m, ring RMSE {rms:.2f} px")
        print(f"  one anchor out {min(diameters):.2f}–{max(diameters):.2f} in")


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit("usage: roundels.py VZ749.jpg WN334.jpg [WN334-port.jpg]")
    report('VZ749', pixels(sys.argv[1], (952, 960)), formation, landmarks,
           [(1, [750., 633.3, 29., 10., -.1])])
    report('WN334', pixels(sys.argv[2], (648, 564)), reg.below, reg.anchors,
           [(-1, [269., 112., 19., 18., 0.]), (1, [287., 494., 17., 12., .04])])
    if len(sys.argv) == 4:
        p = ink(pixels(sys.argv[3], (1229, 434)), [489., 266., 37., 8., .1])
        axis = p[2] * np.array([np.cos(p[4]), np.sin(p[4])])
        print("WN334 side ellipse ends and centre, px")
        print(np.round(np.array([p[:2] - axis, p[:2], p[:2] + axis]), 2))
        for key in ("port", "port-ring"):
            obs = reg.port_anchors if key == "port" else np.vstack((reg.port_anchors, reg.port_ring))
            fit_centre = reg.project(reg.fit(obs, reg.port), reg.port_ring[1:2], reg.port)[0]
            print(f"{key} centre residual {np.linalg.norm(fit_centre - p[:2]):.2f} px")
