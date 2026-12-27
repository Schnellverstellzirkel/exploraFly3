"""Local morphology report from the actual simulation's Olden instances."""
import math
from pathlib import Path
from statistics import median
import struct
import sys


def report(label, roofs):
    nearest, count = [], []
    transverse = parallel = repeated = 0
    for roof in roofs:
        x, y, _, _, dx, dy, length, width = roof[:8]
        peers = [(math.hypot(x - r[0], y - r[1]), r) for r in roofs if roof is not r]
        distance, other = min(peers)
        nearest.append(distance)
        count.append(sum(d <= 100 for d, _ in peers))
        cosine = abs(dx * other[4] + dy * other[5])
        parallel += cosine > math.cos(math.radians(15))
        transverse += cosine < math.sin(math.radians(15))
        repeated += length == 8.25 and width == 5.75
    n = len(roofs)
    print(f"{label:14s} {n:4d} roofs, median nearest {median(nearest):5.1f} m, "
          f"{median(count):3g} within 100 m, parallel {parallel/n:.1%}, "
          f"transverse {transverse/n:.1%}, fallback dimensions {repeated/n:.1%}")


with open("assets/olden.efb", "rb") as f:
    magic, split, region, _ = struct.unpack("<4sIII", f.read(16))
    assert magic == b"EFB1" and region == 1
for folder in sys.argv[1:]:
    print(folder)
    with (Path(folder) / "roofs.tsv").open() as file:
        data = [list(map(float, s.split())) for s in file]
    report("survey", data[:split])
    report("generated", data[split:])
    report("valley", [r for r in data if 4400 < r[0] < 5300 and -2520 < r[1] < -1820])
