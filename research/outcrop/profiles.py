"""Measure chord deviation on the contact surface and on two height surveys."""

import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "geology"))
import outcrop

SITES = [
    ("fjord", "massif", 4360, -15040),
    ("olden", "knee", 6840, 13260),
    ("fjord", "knoll", 4990, -15900),
    ("olden", "strand", -6730, 500),
    ("olden", "overlook", -5600, 1770),
]
RADII = (1, 2, 4, 8)
COLUMNS = ["centre"] + [f"{r}m-{a}" for r in RADII for a in ("strike", "dip")]


def survey(region, label, x, y, kind):
    east, north, offset, _ = outcrop.sites[region]
    outcrop.service = (
        f"https://hoydedata.no/arcgis/rest/services/{kind}/ImageServer/exportImage"
    )
    a, b = x - 512, y - 512
    h = outcrop.read(
        f"loc_{label}_{kind}_1024_50", east + a, north + b, offset, 1024, 1024, 0.5
    )
    return outcrop.coast(h, a, b, 0.5)


def sample(a, x, y):
    return ndimage.map_coordinates(a, [y, x], order=1, mode="nearest")


def offsets(host, weight):
    # Draw once on the host. This keeps centres, slope axes and support
    # identical for both surveys and for every geometry candidate.
    v, u = np.gradient(ndimage.gaussian_filter(host, 1.3), 2.5)
    grade = np.hypot(u, v)
    ok = (weight > 0.75) & (grade > 1.2) & (grade < 5.5)
    ok[:10] = ok[-10:] = ok[:, :10] = ok[:, -10:] = False
    j, i = np.nonzero(ok)
    choose = np.random.default_rng(746).choice(len(i), min(2200, len(i)), replace=False)
    i = i[choose] + np.random.default_rng(1).uniform(-0.5, 0.5, len(choose))
    j = j[choose] + np.random.default_rng(2).uniform(-0.5, 0.5, len(choose))
    a, b = sample(u, i, j), sample(v, i, j)
    h = np.hypot(a, b)
    norm = np.sqrt(1 + h * h)
    t = [[0, 0]]
    for r in RADII:
        t.extend([[r, 0], [-r, 0], [0, r], [0, -r]])
    strike, dip = np.asarray(t)[:, :, None].transpose(1, 0, 2)
    x = i * 2.5 + (-b * strike + a * dip / norm) / h
    y = j * 2.5 + (a * strike + b * dip / norm) / h
    return x, y, -a / norm, -b / norm, 1 / norm


def measure(binary, region, label, east, north):
    with subprocess.Popen(
        [binary, f"assets/{region}.efh", str(east), str(north)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
    ) as proc:
        grid = np.frombuffer(proc.stdout.read(401 * 401 * 8), "=f4").reshape(
            401, 401, 2
        )
        host = grid[:, :, 0]
        x, y, nx, ny, nz = offsets(host, grid[:, :, 1])
        xy = np.stack((x + east - 500, y + north - 500), axis=-1)
        raw, _ = proc.communicate(xy.astype("=f8").tobytes())
        if proc.returncode:
            raise RuntimeError(f"Geometry query failed at {label}")
        physical = np.frombuffer(raw, "=f8").reshape(*x.shape, 3)

    def layer(kind):
        z = survey(region, label, east, north, kind)
        return sample(z, 2 * x + 24, 2 * y + 24)

    dtm, dom = layer("DTM"), layer("DOM")
    # Same diagonal as the host render and contact cells.
    i, j = (x / 2.5).astype(int), (y / 2.5).astype(int)
    u, v = x / 2.5 - i, y / 2.5 - j
    a, b, c, d = host[j, i], host[j, i + 1], host[j + 1, i], host[j + 1, i + 1]
    z = a + (b - a) * u + (c - a) * v + np.minimum(u, v) * (d + a - b - c)
    valid = abs(dom - dtm) < 1.6
    centres = valid[0] & (abs(z[0] - dtm[0]) * nz < 3.0)
    # Horizontal offsets from each centre cancel in the chord difference.
    dx, dy = np.moveaxis(physical[:, :, :2] - xy, 2, 0)
    game = nx * dx + ny * dy + nz * physical[:, :, 2]
    targets = {"dtm": dtm * nz, "dom": dom * nz, "host": z * nz, "mesh": game}
    rows = {}
    for key, q in targets.items():
        fields = [abs(q[0] - dtm[0] * nz)[centres]]
        for k in range(1, len(q), 2):
            keep = centres & valid[k] & valid[k + 1]
            fields.append(abs(0.5 * (q[k] + q[k + 1]) - q[0])[keep])
        rows[key] = fields
    print(label, "centres", centres.sum())
    return rows


def report(results):
    for k, column in enumerate(COLUMNS):
        for label in results[0]:
            data = np.concatenate([r[label][k] for r in results])
            values = np.percentile(data, [50, 90, 98, 99.5]) * 1000
            print(
                f"{column:10s} {label:5s} {len(data):5d}",
                f"{data.mean() * 1000:7.1f}",
                *(f"{v:7.1f}" for v in values),
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "surveys", type=Path, help="Cache for matching 0.5 m Kartverket exports"
    )
    parser.add_argument("--probe", type=Path, default=Path("build/rock-profile"))
    parser.add_argument(
        "--sites", action="store_true", help="Print individual windows as well"
    )
    args = parser.parse_args()
    outcrop.root = args.surveys
    outcrop.root.mkdir(parents=True, exist_ok=True)
    records = [measure(args.probe, *site) for site in SITES]
    print("millimetres, count mean p50 p90 p98 p99.5")
    print("Massif and knee")
    report(records[:2])
    print("Knoll, strand and overlook")
    report(records[2:])
    if args.sites:
        for site, record in zip(SITES, records):
            print(site[1])
            report([record])
