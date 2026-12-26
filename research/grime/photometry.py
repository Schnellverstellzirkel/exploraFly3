"""Read local intensity windows in the same camera as the fuselage survey.

Inputs are model.bin, camera.txt, a native-resolution scan and any number of
game frames at the same pose. The files are read in place. No image output.
"""

from bisect import bisect_left
from math import copysign, cos, sin
from pathlib import Path
from statistics import median
import struct
import sys

from PIL import Image


def hull(mesh):
    rings = {}
    with open(mesh, "rb") as stream:
        count, _ = struct.unpack("II", stream.read(8))
        for x, y, z, material in struct.iter_unpack("ffff", stream.read(count * 16)):
            if material == 0 and -6.5 < y < -1.7:
                rings.setdefault(y, []).append((abs(x), z))
    keys = sorted(rings)
    sections = []
    for key in keys:
        x, z = zip(*rings[key])
        sections.append((max(x), min(z), max(z)))

    def at(y):
        i = bisect_left(keys, y)
        if not 0 < i < len(keys):
            raise ValueError("Missing fuselage section")
        t = (y - keys[i - 1]) / (keys[i] - keys[i - 1])
        return (a + t * (b - a) for a, b in zip(sections[i - 1], sections[i]))

    return at


def camera(mesh, pose):
    at = hull(mesh)
    with open(pose) as stream:
        w, h, cx, cy, scale, inv_d = map(float, stream.readline().split())
        rows = [tuple(map(float, line.split())) for line in stream if line.strip()]

    def project(y, arc):
        width, bottom, top = at(y)
        angle = arc / .68  # body chart in Builder::fuselage
        z = .5 * (top + bottom + (top - bottom) * sin(angle))
        x = copysign(width * cos(angle), rows[2][0])
        u, v, d = (a * x + b * y + c * z for a, b, c in rows)
        k = scale / (1. - inv_d * d)
        return round(cx + u * k), round(cy + v * k)

    return (w, h), project


def sample(im, xy):
    def code(px):
        if isinstance(px, tuple):
            return .2126 * px[0] + .7152 * px[1] + .0722 * px[2]
        return px

    x, y = xy
    return median(code(im.getpixel((u, v)))
                  for u in range(x - 3, x + 4)
                  for v in range(y - 1, y + 2))


def compare(mesh, pose, *images):
    size, project = camera(mesh, pose)
    ys = [-2.85, -3.05, -3.25]
    patches = [[project(y, arc) for y in ys] for arc in (-.19, -.32)]
    print(Path(pose).stem, "shoulder / lower panel", *patches)
    for path in images:
        with Image.open(path) as im:
            if im.size != size or im.mode not in ("RGB", "RGBA", "L"):
                raise ValueError(f"Unexpected size or encoding for {path}")
            def read(dx, dy):
                return [median(sample(im, (x + dx, y + dy)) for x, y in row)
                        for row in patches]

            upper, lower = read(0, 0)
            # Translate the measurement coordinates without resampling the image.
            shifts = [read(dx, dy) for dx in (-2, 0, 2) for dy in (-2, 0, 2)]
            contrasts = [100. * (1. - b / a) for a, b in shifts]
        print(f"{Path(path).name:28} {upper:6.1f} {lower:6.1f}  "
              f"local contrast {100. * (1. - lower / upper):6.2f}%  "
              f"±2 px range {min(contrasts):5.1f} to {max(contrasts):5.1f}%")


if __name__ == "__main__":
    if len(sys.argv) < 4:
        raise SystemExit("photometry.py model.bin camera.txt scan.jpg [frame.png ...]")
    compare(*sys.argv[1:])
