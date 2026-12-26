"""Estimate a lab camera for the WN334 underside or port photograph.

Numerical landmarks only. Reads no image and writes no image. A model-space
example camera can be passed to the private Vulkan inspection tool on stdin.
"""
import math
import sys
from dataclasses import dataclass
import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

# Approximate 3-D landmarks (m) and independently picked 2-D anchors (px)
# on https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg (648 x 564).
# The port fold is largely hidden by stores on WN334. The ink at the end of
# the fuselage could be either the tail lamp or rudder. Neither anchors pose.
anchors = np.array([
    [0, 5.75, 0, 47, 284], [0, 5.19, 0, 72, 285], [0, 4.715, 0, 90, 286],
    [-6.7056, .212, -.255, 259, 17], [6.7056, .212, -.255, 293, 551],
    [2.65, 1.34, -.55, 230, 411], [2.65, -1.41, -.61, 346, 425],
    [-6.175, .89, -.27, 237, 42], [-6.175, -.60, -.29, 297, 44],
    [6.175, .89, -.27, 266, 535], [6.175, -.60, -.29, 318, 538],
    [-3.063, -6.13, .669, 573, 187], [3.063, -6.13, .669, 565, 429],
])

# These observations are held out of the pose solve.
checks = {
    "door forward": [0, -4.293, -.657, 477, 331],
    "door aft": [0, -5.44, -.565, 529, 334],
    "hook pivot": [0, -5.503, -.565, 533, 334],
    "hook bill": [0, -7.02, -.40, 598, 337],
    "port hinge": [-2.822, -6.424, .64, 584, 198],
    "starboard hinge": [2.822, -6.424, .64, 573, 424],
    "spring outboard": [-1.445, -6.884, .373, 603, 263],
    "spring inboard": [-.338, -6.884, .19, 602, 312],
    "trim outboard": [1.445, -6.884, .373, 596, 376],
    "trim inboard": [.338, -6.884, .19, 596, 342],
}
targets = np.array(list(checks.values()))
initial = np.array([[0, -1., 0], [1., 0, 0], [0, 0, 1.]])
centre = np.array([324., 282.])


@dataclass(frozen=True)
class View:
    axes: np.ndarray
    principal: np.ndarray
    offset: tuple
    scale: float
    robust_scale: float


def axes(azimuth, elevation):
    a, e = map(math.radians, (azimuth, elevation))
    ca, sa, ce, se = math.cos(a), math.sin(a), math.cos(e), math.sin(e)
    return np.array([[ca, -sa, 0.], [sa * se, ca * se, -ce], [sa * ce, ca * ce, se]])


below = View(initial, centre, (-20., 25.), 42., 3.)
port = View(axes(90., 5.), np.array([614.5, 217.]), (-50., 29.), 78., 4.)
# Port view of WN334, https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg
# (1229 x 434). The wingtip is ambiguous in this projection, and the
# overlapping tailplane and finlet make poor constraints on the camera.
port_anchors = np.array([
    [0, 5.75, 0, 95, 236], [0, 4.715, 0, 177, 236],
    [0, 4.0, .70, 225, 182], [0, 4.0, -.76, 225, 301],
    [0, -5.854, 3.275, 1014, 18], [0, -6.11, 2.52, 1030, 70],
    [0, -6.57, 2.52, 1068, 71], [0, -7.127, .70, 1110, 222],
    [0, .064, 1.782, 554, 123], [0, .394, 1.68, 515, 129],
    [-.57, -1.78, .322, 685, 226], [-.49, -2.409, .346, 737, 225],
])
port_checks = {
    "hook pivot": [0, -5.503, -.565, 979, 317],
    "hook bill": [0, -7.02, -.40, 1108, 306],
}
# A second registration can use the port ring measured from below.
# Nearly end-on projected span otherwise leaves camera range uncertain.
# The two axial points approximate the major-axis ends in the port view.
port_ring = np.array([
    [-4.774, .4681, -.49467, 451., 264.],
    [-4.774, .063, -.48949, 488., 266.],
    [-4.774, -.3421, -.47328, 525., 268.],
])


def pose(p, view=below):
    r = Rotation.from_rotvec(p[:3]).as_matrix() @ view.axes
    x, y, focal, dist = p[3:]
    return r, dist * np.array([x / focal, y / focal, 1.]), focal


def project(p, points, view=below):
    r, t, f = pose(p, view)
    eye = points[:, :3] @ r.T + t
    return eye[:, :2] * (f / eye[:, 2:]) + view.principal


def fit(points, view=below, start=None):
    def residual(p):
        return (project(p, points, view) - points[:, 3:]).ravel()
    starts = [[.4 * i, .25 * j, .05, *view.offset, view.scale * d, d]
              for i in [-1, 1] for j in [-1, 1] for d in [20, 80]]
    solutions = (
        least_squares(residual, seed,
                      bounds=([-1, -1, -1, -220, -220, 600, 12],
                              [1, 1, 1, 300, 220, 35000, 500]),
                      loss="soft_l1", f_scale=view.robust_scale)
        for seed in (starts if start is None else [start])
    )
    return min(solutions, key=lambda x: x.cost).x


def rms(d):
    return np.sqrt(np.mean(np.sum(d * d, axis=1)))


def inspect(view, landmarks, observations, obscured):
    params = fit(landmarks, view)
    matrix, translation, focal = pose(params, view)
    vfov = 2 * math.atan2(view.principal[1], focal)
    camera = np.concatenate((-matrix.T @ translation, matrix[0], matrix[2], -matrix[1], [vfov]))
    print(*camera)
    print(f"focal {focal:.2f} px, vertical FOV {math.degrees(vfov):.2f} deg", file=sys.stderr)
    err = rms(project(params, landmarks, view) - landmarks[:, 3:])
    print(f"anchor RMSE {err:.3f} px", file=sys.stderr)
    held = np.array(list(observations.values()))
    estimate = project(params, held, view)
    diff = estimate - held[:, 3:]
    for name, xy, d in zip(observations, estimate, diff):
        print(f"{name:18s} projected {xy[0]:6.2f} {xy[1]:6.2f}, residual {d[0]:+5.2f} {d[1]:+5.2f} px",
              file=sys.stderr)
    print(f"held-out RMSE {rms(diff):.3f} px", file=sys.stderr)
    other = fit(np.vstack((landmarks, obscured)), view)
    alt = project(other, held, view) - held[:, 3:]
    print(f"held-out RMSE incl. obscured anchors {rms(alt):.3f} px", file=sys.stderr)


if __name__ == "__main__":
    if sys.argv[1:] in (["port"], ["port-ring"]):
        points = np.vstack((port_anchors, port_ring)) if sys.argv[1] == "port-ring" else port_anchors
        inspect(port, points, port_checks, [[-6.7056, .212, -.255, 433, 215]])
    elif len(sys.argv) == 1:
        inspect(below, anchors, checks,
                [[-2.65, 1.34, -.55, 222, 170], [-2.65, -1.41, -.61, 334, 176],
                 [0, -7.127, .709, 609, 334]])
    else:
        sys.exit("usage: registration.py [port|port-ring]")
