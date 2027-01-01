#!/usr/bin/env python3
"""Extract Kartverket N50 land cover contours in UTM 32 metres.

This reader deliberately supports only the compound polygons in the cited
SOSI delivery. Preserve holes and shared edges by using a single even-odd
fill over every curve in each face. Keep all coordinates as integer cm to
detect an incomplete or disconnected ring before emitting its segments.
"""
from collections import Counter
from pathlib import Path
import re
import sys
import zipfile


def fields(archive, feature=b"DyrketMark"):
    label = b"..OBJTYPE " + feature
    with zipfile.ZipFile(archive) as z:
        path, = (n for n in z.namelist() if n.endswith("_25832_N50Arealdekke_SOSI.sos"))
        data = z.read(path)
    header = data[:1024].decode("utf-8-sig")
    for test in ("...KOORDSYS 22", "...ORIGO-NØ 0 0", "...ENHET 0.01", "..TEGNSETT UTF-8"):
        if test + "\r\n" not in header and test + "\n" not in header:
            raise ValueError(f"{archive}: unsupported header, missing {test}")

    spans = list(re.finditer(rb"^\.([A-Z]+) (\d+):", data, re.M))
    entries = [(m[1], int(m[2]), m.end(), n.start()) for m, n in zip(spans, spans[1:])]
    entries.append((spans[-1][1], int(spans[-1][2]), spans[-1].end(), len(data)))
    curves = {k: (a,b) for kind,k,a,b in entries if kind == b"KURVE"}
    for kind, k, a, b in entries:
        if kind != b"FLATE" or label not in data[a:b].splitlines():
            continue
        coords = []
        ends = Counter()
        for ref in re.findall(rb":(-?\d+)", data[a:b]):
            start, end = curves[abs(int(ref))]
            pts = [(int(x),int(y)) for y,x in re.findall(rb"^(\d+) (\d+)", data[start:end], re.M)]
            if len(pts) < 2:
                raise ValueError(f"Empty curve {ref}")
            ends[pts[0]] += 1
            ends[pts[-1]] += 1
            coords.extend(zip(pts, pts[1:]))
        if not coords or any(c % 2 for c in ends.values()):
            raise ValueError(f"Unclosed face {k}")
        yield k, coords


def extract(path, output):
    count = points = 0
    with output.open("w") as out:
        for face, lines in fields(path):
            xs, ys = zip(*(p for line in lines for p in line))
            if min(xs)>=38609600 or min(ys)>=685009600 or max(xs)<=38200000 or max(ys)<=684600000:
                continue
            count += 1
            points += len(lines)
            for (x,y),(u,v) in lines:
                print(face, x-38200000, y-684600000, u-38200000, v-684600000, file=out)
    print(f"{count} polygons, {points} edges, integer cm relative to E382000 N6846000")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: contours.py STRYN.zip OUTPUT.tsv")
    extract(Path(sys.argv[1]), Path(sys.argv[2]))
