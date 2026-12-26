"""Reproject native game mesh landmarks into registered S.4 photographs."""
import argparse
from math import dist, sqrt
from pathlib import Path
from statistics import mean
from struct import iter_unpack, unpack_from


# Approximate centres at the front of the opening, including narrow edge-on
# views. Coordinates in the native scans, x right, y down, as in fuselagefit.
MARKS = {
    "oil": [
        ("WN334-side", -1, 340, 284),
        ("VZ753", -1, 230, 359),
        ("VZ796", 1, 723, 376),
        ("WN334-belly", -1, 174, 286),
        ("WN334-belly", 1, 177, 335),
        ("VZ757", 1, 698, 294),
    ],
    "side": [
        ("WN334-side", -1, 348, 225),
        ("VZ753", -1, 245, 309),
        ("VZ796", 1, 712, 334),
    ],
    "lower": [
        ("WN334-side", -1, 360, 264),
        ("VZ796", 1, 704, 357),
        ("VZ757", 1, 685, 278),
    ],
    "gear": [
        ("VZ796", 1, 861, 344),
        ("VZ757", 1, 808, 281),
    ],
}
# Front extrema in axial slabs of each duct, bounded in height to avoid
# including other hardware. Finish 13 is the rolled liner.
REGIONS = {
    "oil": (2.40, 2.50, -.75, -.30, 24),
    "side": (2.32, 2.41, -.10, .35, 12),
    "lower": (2.18, 2.26, -.36, -.20, 10),
    "gear": (4.39, 4.46, -.24, -.06, 12),
}


def read_mesh(file):
    data = file.read_bytes()
    nv, ni = unpack_from("II", data)
    if len(data) != 8 + 16 * nv + 4 * ni or ni % 3:
        raise ValueError("Expected the indexed rest mesh from fuselagefit")
    return [v for v in iter_unpack("ffff", data[8:8 + 16 * nv]) if v[3] == 13]


def opening(vertices, region, sign):
    y0, y1, z0, z1, count = REGIONS[region]
    faces = [(x, y, z) for x, y, z, _ in vertices
             if sign * x > .35 and y0 < y < y1 and z0 < z < z1]
    front = max(p[1] for p in faces)
    rim = [p for p in faces if p[1] == front]
    if len(rim) != count:
        raise ValueError(f"{region} {sign:+d} at {front} has {len(rim)} samples, expected {count}")
    return tuple(map(mean, zip(*rim)))


def project(camera, point):
    def dot(row):
        return sum(a * b for a, b in zip(camera[row:row+3], point))
    scale = camera[4] / (1. - camera[5] * dot(12))
    return camera[2] + scale * dot(6), camera[3] + scale * dot(9)


def rms(errors):
    return sqrt(mean(e * e for e in errors))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mesh", type=Path)
    parser.add_argument("--camera-dir", type=Path, help="write camera files for fuselage-shot")
    args = parser.parse_args()
    mesh = read_mesh(args.mesh)
    cameras = {}
    if args.camera_dir:
        args.camera_dir.mkdir(exist_ok=True, parents=True)
    for line in Path(__file__).with_name("registration.txt").read_text().splitlines():
        name, values = line.split(" ", 1)
        cameras[name] = list(map(float, values.split()))
        if args.camera_dir:
            (args.camera_dir / f"{name}.txt").write_text(values + "\n")

    print("opening    scan        side   mark      projected        error px")
    for group, marks in MARKS.items():
        errors = []
        prior = []
        for name, sign, u, v in marks:
            centre = opening(mesh, group, sign)
            p, q = project(cameras[name], centre)
            errors.append(dist((p, q), (u, v)))
            print(f"{group:10} {name:11} {sign:+d}   {u:3d} {v:3d}   {p:6.2f} {q:6.2f}   {errors[-1]:5.2f}")
            if group == "oil":
                # Mean of the former maximum-y ring after duplicate seam removal.
                old = (sign * .992, 1.643343, -.465059)
                prior.append(dist(project(cameras[name], old), (u, v)))
        print(f"  {group}  RMS {rms(errors):.2f} px, max {max(errors):.2f} px")
        if prior:
            print(f"  Former RMS {rms(prior):.2f} px, max {max(prior):.2f} px")


if __name__ == "__main__":
    main()
