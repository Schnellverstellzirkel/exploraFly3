"""Numerical metrology of Wyvern panel photographs. No images are stored or produced."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
import sys

import numpy as np


HERE = Path(__file__).resolve().parent
# Bounds of the visible photograph in the 1953 Fig. 2 spread, half-open pixels.
PHOTO = np.array([70, 105, 1052, 941], dtype=float)
# Faceplates on installation sheets A and C of Smiths D.M.1 and D.M.4.
# These give approximate envelopes for the S.4.
REF_MM = {"airspeed": 3.26 * 25.4, "variometer": 3.25 * 25.4}


def data(filename):
    with open(filename, newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def keyed(rows):
    by_key = {r["id"]: r for r in rows}
    assert len(by_key) == len(rows)
    return by_key


def xy(row):
    return np.array([float(row[k]) for k in ("x_px", "y_px")])


def radius(row):
    return np.array([float(row[k]) for k in ("rx_px", "ry_px")])


def reprojection_errors(primary, reprint):
    """Fit independent scan-to-scan affine transforms with the test point omitted."""
    assert reprint.keys() <= primary.keys()
    points = np.array([xy(primary[k]) for k in reprint])
    X = np.column_stack((points, np.ones(len(points))))
    Y = np.array([xy(r) for r in reprint.values()])
    errors = {}
    for i, key in enumerate(reprint):
        mask = np.arange(len(Y)) != i
        fit, _, rank, _ = np.linalg.lstsq(X[mask], Y[mask], rcond=None)
        assert rank == 3
        errors[key] = np.linalg.norm(X[i] @ fit - Y[i])
    return errors


def verify_scales(check_file=None):
    groups = defaultdict(list)
    for row in data(HERE / "scales.csv"):
        key = row["id"], "" if row["id"] == "airspeed" else row["region"]
        groups[key].append((float(row["reading"]), float(row["angle_degrees"])))
    for key, pairs in groups.items():
        changes = np.diff(np.asarray(pairs), axis=0)
        assert np.all(changes[:, 0] > 0) and np.all(changes[:, 1] != 0)
        assert np.all((changes[:, 1] < 0) == (key[1] == "turn"))
    assert dict(groups["variometer", "main"])[0] == -90
    assert dict(groups["turnSlip", "slip"])[0] == 0
    assert dict(groups["turnSlip", "turn"])[0] == 180
    assert dict(groups["airspeed", ""])[600] > 720
    if check_file is not None:
        anchors = {}
        for line in check_file.read_text().splitlines():
            if line.startswith("#define WYVERN_"):
                _, macro, raw = line.split(maxsplit=2)
                anchors[macro] = np.array([float(v) for v in raw.split(",")])
        checked = 0
        for key, macro in [(("airspeed", ""), "WYVERN_ASI"),
                           (("mach", "main"), "WYVERN_MACH"),
                           (("radioHeight", "low"), "WYVERN_RADIO")]:
            expected = np.asarray(groups[key])[:, 1]
            np.testing.assert_array_equal(expected, anchors[macro])
            checked += len(expected)
        rate, angle = np.asarray(groups["variometer", "main"]).T
        np.testing.assert_allclose(angle, -90 + anchors["WYVERN_CLIMB"] * rate / 1000)
        print(checked + len(rate), "anchors agree with", check_file, file=sys.stderr)
    return sum(map(len, groups.values()))


def report():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-file", type=Path, help="Compare against cockpit_scales.inc")
    args = parser.parse_args()
    primary = keyed(data(HERE / "landmarks.csv"))
    reprint = keyed(data(HERE / "reprint.csv"))
    errors = reprojection_errors(primary, reprint)
    confidence = np.array(list(errors.values()))
    count = verify_scales(args.check_file)
    print(f"{len(primary)} locations, {len(errors)} repeated, {count} scale anchors",
          file=sys.stderr)
    print("Leave-one-out reprint residual percentiles (50, 90, 100 px)",
          np.round(np.percentile(confidence, (50, 90, 100)), 2),
          max(errors, key=errors.get), file=sys.stderr)
    size = PHOTO[2:] - PHOTO[:2]
    scales = [mm / (2 * radius(primary[k])) for k, mm in REF_MM.items()]
    sx, sy = np.mean(scales, axis=0)
    print(f"Central scale {sx:.4f} mm/px across and {sy:.4f} mm/px down", file=sys.stderr)
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(("id", "group", "u", "v", "ru", "rv", "centre_x_mm", "centre_up_mm",
                  "centre_radius_mm", "reprint_error_px"))
    centre = xy(primary["horizonBall"])
    for key, row in primary.items():
        position = xy(row)
        radii = radius(row)
        fractions = np.concatenate(((position - PHOTO[:2]) / size, radii / size))
        assert np.all(fractions > 0) and np.all(fractions < 1)
        local = ["", "", ""]
        if row["group"] == "centre":
            # Use two known case families as a local dimensional reference.
            # No extrapolation across the independent angled side consoles.
            x, z = (position - centre) * [sx, -sy]
            r = np.mean(radii * [sx, sy])
            local = [f"{v + 0.:.1f}" for v in [x, z, r]]
        out.writerow([key, row["group"], *(f"{v:.6f}" for v in fractions), *local,
                      f"{errors[key]:.2f}" if key in errors else ""])


if __name__ == "__main__":
    report()
