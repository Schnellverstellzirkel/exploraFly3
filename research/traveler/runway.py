"""Runway-space reprojection. Units in metres relative to the surface at the north-west end."""

import numpy as np
from scipy.optimize import least_squares
from cabin import K


# Axis convention of the engine, right / forward / up.
def axes(q):
    h, p, b = q[3:]
    right = np.array([np.cos(h), -np.sin(h), 0.0])
    f = np.array([np.sin(h) * np.cos(p), np.cos(h) * np.cos(p), np.sin(p)])
    up = np.cross(right, f)
    return np.array(
        [right * np.cos(b) - up * np.sin(b), f, up * np.cos(b) + right * np.sin(b)]
    )


def elevation(y):
    return np.interp(
        y,
        [0.0, 100.0, 200.0, 300.0, 400.0, 600.0, 1100.0, 1700.0],
        [0.0, 0.42, 0.79, 1.21, 1.70, 2.57, 3.83, 4.65],
    )


def project(q, xy):
    p = np.asarray(xy)
    x, y, z = axes(q) @ (np.vstack((p.T, elevation(p[:, 1]))) - q[:3, None])
    return np.column_stack([x, -z]) / y[:, None] * K[0, 0] + K[:2, 2]


stripes = np.array([-13.12, -9.62, -6.12, -2.62, 2.62, 6.12, 9.62, 13.12])
arrows = np.array([-11.43, -3.81, 3.81, 11.43])
# Centre of each arrowhead, near/far ends of threshold and bars.
landmarks = np.array(
    [
        [0, 90.26, 867, 839],
        [0, 113.95, 832, 733],
        [0, 125.88, 825, 704],
        [0, 151.22, 814, 654],
        [0, 174.96, 804, 632],
        [0, 186.84, 800, 622],
        *[
            [x, 206.62, u, v]
            for x, u, v in zip(arrows, [680, 758, 835, 909], [612, 608, 603, 598])
        ],
        [-15.24, 211, 654, 612],
        [15.24, 211, 935, 595],
        [-13.12, 219, 672, 608],
        [13.12, 219, 912, 593],
        [-13.12, 264, 690, 587],
        [13.12, 264, 887, 575],
        [-9, 547, 741, 537],
        [9, 547, 806, 535],
    ]
)


def solve():
    def loss(q):
        return (project(q, landmarks[:, :2]) - landmarks[:, 2:]).ravel()

    q = least_squares(
        loss, [0.0, 44.0, 11.0, 0.12, -0.026, 0.07], loss="soft_l1", f_scale=3.0
    )
    print(q.x, "deg", np.rad2deg(q.x[3:]))
    print(np.column_stack([landmarks[:, :2], loss(q.x).reshape(-1, 2)]).round(2))
    print("vanishing", project(q.x, [[0, 1e7]]))
    return q.x


if __name__ == "__main__":
    solve()
