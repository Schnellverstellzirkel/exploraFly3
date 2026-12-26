"""Camera fit for two photographs in A.P. 4272C Part VI, first edition.

Inputs are observations of hardware in the raw 2150x1077 and 2193x1113
page scans. The photographs, game frames and all runtime state stay out
of this numeric test. Positions in metres are fixed before fitting.
"""
import argparse
import numpy as np
from scipy.optimize import least_squares


# Name, pixel column and row, then the part centre in body axes. The
# rotating throttle grip and unfastened seat harness are excluded.
# Keep the first assembled layout for the same-observation comparison.
PORT = [
    ("trim",    1568, 754, -.231, -.142, .809),
    ("HP",      1600, 507, -.245, -.002, .913),
    ("damper",  1697, 553, -.234, .056, .862),
    ("pump",    1521, 268, -.327, -.127, 1.005),
    ("hood",    1917, 176, -.333, .212, 1.006),
    ("start",   1777, 570, -.308, .227, .847),
    ("fuel",    1942, 563, -.275, .279, .855),
    ("rudder",  1596, 611, -.253, -.146, .832),
    ("aileron", 1528, 610, -.253, -.184, .832),
    ("case",    1463, 505, -.302, -.145, .852),
    ("API",     1986, 701, -.211, .252, .754),
    ("OAT",     1920, 783, -.207, .220, .684),
]
STARBOARD = [
    ("VHF",    1407, 654, .280, -.008, .842),
    ("breaker",1570, 593, .289, -.145, .858),
    ("ground", 1475, 616, .288, -.102, .843),
    ("flood",  1573, 363, .339, -.153, .964),
    ("ext",    1173, 325, .343, .132, .970),
    ("crank",  1225, 392, .250, .086, .947),
    ("kit",    1859, 499, .307, -.343, .922),
    ("plate",  1190, 594, .279, .137, .834),
    ("vent",   1380, 401, .348, .010, .955),
    ("limit",  1637, 677, .261, -.207, .844),
    ("beacon", 1668, 592, .302, -.227, .860),
]


def revised(points):
    # Measurements at the revised controls. Toggle switches are picked at
    # their pivot, indicators on their face, and handgrips on their end.
    hardware = {
        "trim":    (-.222, -.061, .746),
        "pump":    (-.349, -.087, 1.095),
        "hood":    (-.324, .211, 1.153),
        "start":   (-.241, .131, .863),
        "fuel":    (-.271, .249, .855),
        "rudder":  (-.237, -.017, .852),
        "aileron": (-.237, -.057, .852),
        "case":    (-.291, -.140, .875),
        "API":     (-.238, .252, .754),
        "OAT":     (-.234, .220, .684),
        "VHF":     (.277, -.031, .835),
        "ground":  (.274, -.102, .843),
        "flood":   (.339, -.142, 1.018),
        "ext":     (.343, .142, 1.025),
        "crank":   (.250, .072, .985),
        "plate":   (.279, .126, .834),
        "vent":    (.348, -.011, .978),
        "limit":   (.253, -.207, .844),
    }
    return [p[:3] + hardware.get(p[0], p[3:]) for p in points]


def fit(points, side, centre, updated):
    names = [p[0] for p in points]
    observed, world = np.split(np.array([p[1:] for p in points]), [2], axis=1)
    # Roller-axis endpoints. Only height relative to the photographed
    # runner is known at these stations, so constrain a line, not two pixels.
    if updated:
        rail = np.array([[side * (.347 + .021 * y), y, 1.145 - .050 * y] for y in (-.263, .195)])
        station = .153 if side < 0 else .116
        plaque = (side * .365, station, 1.180 - .05 * station)
    else:
        rail = np.array([[side * .355, y, 1.073 - .030 * y] for y in (-.263, .195)])
        plaque = (side * .348, .171, 1.030)
    roller_centres = ([(1193, 222), (1275, 220), (1647, 209), (1727, 208)] if side < 0
                      else [(1224, 228), (1305, 223), (1680, 219), (1762, 215)])
    slope, intercept = np.polyfit(*np.array(roller_centres).T, 1)

    def project(p, calibration):
        x, y, z, yaw, elevation, bank, focal = calibration
        az, el, roll = np.radians([yaw, elevation, bank])
        r = np.array([np.cos(az), -np.sin(az), 0.])
        f = np.cross([0, 0, 1], r) * np.cos(el) + [0., 0., np.sin(el)]
        r = r * np.cos(roll) - np.cross(r, f) * np.sin(roll)
        a = (p - [x, y, z]) @ np.stack([r, -np.cross(r, f), f], axis=1)
        return a[:, :2] * focal / np.maximum(a[:, 2:], .01) + centre

    def residual(calibration, include):
        rail_pixels = project(rail, calibration)
        line_error = rail_pixels[:, 1] - slope * rail_pixels[:, 0] - intercept
        return np.r_[(project(world, calibration) - observed)[include].ravel(), line_error]

    guess = [-side * .14, -.05, 1.24, side * 90., -40., 0., 930.]
    limits = ([-.35, -.28, 1.05, 90 * side - 25, -72, -20, 450.],
              [.35, .28, 1.68, 90 * side + 25, -10, 20, 2100.])

    def solve(include):
        result = least_squares(residual, guess, bounds=limits, loss="soft_l1",
                               f_scale=24, args=(include,))
        if not result.success:
            raise RuntimeError(result.message)
        return result

    indices = np.arange(len(points))
    result = solve(indices)
    delta = project(world, result.x) - observed
    distance = np.linalg.norm(delta, axis=1)
    # Leave each part out of the camera solve once. This probes sensitivity
    # to the correspondences. The artwork still uses the same reference.
    holdout = []
    for i in indices:
        camera = solve(indices[indices != i])
        xy = project(world[i:i + 1], camera.x)[0]
        holdout.append(np.linalg.norm(xy - observed[i]))
    print("Port" if side < 0 else "Starboard", "median %.1f px, max %.1f px" %
          (np.median(distance), distance.max()))
    print("Omitted-part median %.1f px, max %.1f px" % (np.median(holdout), max(holdout)))
    # This point is excluded from all solves. Its vertical error detects
    # a hood label placed on the wrong side of the roller assembly.
    target = (1816, 146) if side < 0 else (1240, 164)
    dx, dy = project(np.array([plaque]), result.x)[0] - target
    print(f"Hood placard error {dx:+.1f}, {dy:+.1f} px")
    print("Eye (m), yaw, pitch, roll (degrees), focal (px)", result.x.round(4))
    print("Active bounds", result.active_mask)
    print("  part          dx     dy  omitted")
    for name, (dx, dy), omitted in zip(names, delta, holdout):
        print(f"  {name:8}  {dx:+6.1f} {dy:+6.1f} {omitted:7.1f}")
    return result.x


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cameras", help="Write the revised camera fits to this text file.")
    args = parser.parse_args()
    cameras = []
    for plates in (PORT, STARBOARD):
        for label, points in (("First layout", plates), ("Revised", revised(plates))):
            print(label)
            if plates is PORT:
                camera = fit(points, -1, (1556, 514), label == "Revised")
            else:
                camera = fit(points, 1, (1505, 511), label == "Revised")
            if label == "Revised":
                cameras.append(camera)
    if args.cameras:
        np.savetxt(args.cameras, cameras, fmt="%.9f")
