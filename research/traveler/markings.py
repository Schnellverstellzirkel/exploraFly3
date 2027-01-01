"""Build the surveyed paint as disjoint, linearly swept spans, in metres."""

import argparse
import struct
import subprocess
from itertools import pairwise
from pathlib import Path

import numpy as np


def strokes(number):
    # Sections of the filled stencils, in feet, rising from the baseline.
    # Each cross section gives height and the left and right contour.
    if number == 0:
        yield (0, 0, 20), (10, 0, 20)
        yield (10, 0, 5), (50, 0, 5)
        yield (10, 15, 20), (50, 15, 20)
        yield (50, 0, 20), (60, 0, 20)
    elif number == 1:
        yield (0, 0, 5), (50, 0, 5)
        yield (50, -2, 5), (58, -2, 5), (60, 0, 5)
    elif number == 2:
        yield (0, 0, 20), (10, 0, 20)
        yield (10, 0, 5), (18, 0, 5), (41, 15, 20), (50, 15, 20)
        yield (44, 0, 5), (50, 0, 5)
        yield (50, 0, 20), (60, 0, 20)
    elif number == 3:
        yield (0, 0, 20), (10, 0, 20)
        yield (10, 15, 20), (19, 15, 20), (29, 3, 13), (36, 11.4, 20), (39, 15, 20), (50, 15, 20)
        yield (50, 0, 20), (60, 0, 20)
    else:
        raise ValueError("Unsurveyed stencil")


FOOT = 0.3048


class Layout:
    def __init__(self, length, offset, slope):
        self.length = length
        self.offset = offset
        self.slope = slope
        self.pieces = []

    def span(self, y0, y1, l0, r0, l1, r1, *, yellow=False):
        a, b = max(0.0, y0), min(y1, self.length)
        if b <= a:
            return
        assert l0 <= r0 and l1 <= r1

        def edge(y, x0, x1):
            return self.offset + self.slope * y + x0 + (y - y0) * (x1 - x0) / (y1 - y0)

        self.pieces.append(
            (a, b, edge(a, l0, l1), edge(a, r0, r1), edge(b, l0, l1), edge(b, r0, r1), yellow)
        )

    def stripe(self, x, y, width, length, *, yellow=False):
        left, right = x - 0.5 * width, x + 0.5 * width
        self.span(y, y + length, left, right, left, right, yellow=yellow)

    def arrow(self, x, y):
        # The two legs meet at a triangular cap, with no double coverage.
        reach, outer, width = 45 * FOOT, 7.5 * FOOT, 3 * FOOT
        cap = width * reach / outer
        self.span(y - reach, y - cap, x - outer, x - outer + width, x - width, x)
        self.span(y - reach, y - cap, x + outer - width, x + outer, x, x + width)
        self.span(y - cap, y, x - width, x + width, x, x)

    def digit(self, number, x, base, sign=1):
        for stations in strokes(number):
            for a, b in pairwise(stations):
                y, l, r = a
                h, u, v = b
                scale = FOOT * sign
                if sign > 0:
                    self.span(
                        base + y * scale,
                        base + h * scale,
                        x + l * scale,
                        x + r * scale,
                        x + u * scale,
                        x + v * scale,
                    )
                else:
                    self.span(
                        base + h * scale,
                        base + y * scale,
                        x + v * scale,
                        x + u * scale,
                        x + r * scale,
                        x + l * scale,
                    )

    def spans(self):
        return np.asarray([row[:-1] for row in sorted(self.pieces)], dtype="<f4")

    def colours(self):
        return [row[-1] for row in sorted(self.pieces)]


def lead_on(design, arrow_tail):
    # Six-inch taxiway guide with three feet clear to the arrow shaft.
    # A 100 ft turn meets the parallel portion at station 120 ft.
    x, width = -4 * FOOT, 0.5 * FOOT
    radius, tangent = 100 * FOOT, 120 * FOOT

    def section(theta):
        # A horizontal cut through two concentric circular arcs.
        dy = radius * np.sin(theta)
        inside, outside = radius - width / 2, radius + width / 2
        left = x - radius + np.sqrt(inside**2 - dy**2)
        right = x - radius + np.sqrt(outside**2 - dy**2)
        return tangent + dy, left, right

    # Start just beyond the pavement boundary. Three-degree chords
    # deviate by less than 11 mm at this radius.
    for a, b in pairwise(np.deg2rad(np.arange(-60, 1, 3))):
        y, left, right = section(a)
        end, u, v = section(b)
        design.span(y, end, left, right, u, v, yellow=True)

    # Interrupt the guide for the left wing of the first full arrow.
    # At x = -4 ± .25 ft its sloping edges cross these two stations.
    stop, restart = arrow_tail + 76.5 * FOOT, arrow_tail + 97.5 * FOOT
    design.stripe(x, tangent, width, stop - tangent, yellow=True)
    design.stripe(x, restart, width, tangent + 200 * FOOT - restart, yellow=True)


def main_strip():
    design = Layout(1829.061294, 0.192, -0.000210)
    bar = 210.73
    last_tail = 152.66
    lead_on(design, last_tail - 400 * FOOT)
    # FAA figure A-7. The shaft continues five feet into the open head.
    # Preserve the surveyed starts and 200-foot cadence of the shafts.
    for k in range(4):
        tail = last_tail - 200 * FOOT * k
        design.arrow(0.0, tail + 120 * FOOT)
        design.stripe(0.0, tail, 1.5 * FOOT, 80 * FOOT)
    for x in (-11.43, -3.81, 3.81, 11.43):
        design.arrow(x, bar - 5 * FOOT)
    design.stripe(0.0, bar, 30.48, 10 * FOOT)
    # The approach shows a ten-foot gap beyond the ten-foot bar after
    # remarking. Keep the surveyed far ends of the stripes (markings.md).
    start = bar + 20 * FOOT
    for sign in (-1, 1):
        for k in range(4):
            centre = (2.633 + 3.51 * k) * sign
            design.stripe(centre, start, 1.755, 265.65 - start)
            design.stripe(centre, 1776.99, 1.755, 45.72)
        for aim in [525.05, 1472.54]:
            design.stripe(sign * 10.4, aim, 6.096, 45.72)
    design.digit(1, -5.88, 278.07)
    design.digit(2, 0.20, 278.07)
    design.digit(3, 8.382, 1764.80, -1)
    design.digit(0, -2.286, 1764.80, -1)
    # The pitch is shortened symmetrically at midfield.
    for k in range(11):
        design.stripe(0.0, 308.63 + 60.96 * k, 0.9144, 36.576)
        design.stripe(0.0, 1087.97 + 60.96 * k, 0.9144, 36.576)
    for start in (979.18, 1033.54):
        design.stripe(0.0, start, 0.9144, 30.48)
    return design


def cross_strip():
    design = Layout(1095.658012, -0.130, -0.00078)
    design.digit(3, -3.048, 5.86)
    design.digit(2, 7.23, 1088.74, -1)
    design.digit(1, -3.44, 1088.74, -1)
    for k in range(5):
        design.stripe(0.0, 36.84 + 60.96 * k, 0.762, 36.576)
    # The midfield join interrupts the cadence in both directions.
    design.stripe(0.0, 341.64, 0.762, 42.24)
    design.stripe(0.0, 416.24, 0.762, 36.576)
    design.stripe(0.0, 477.58, 0.762, 36.576)
    design.stripe(0.0, 538.80, 0.762, 32.34)
    for k in range(8):
        design.stripe(0.0, 595.52 + 60.96 * k, 0.762, 36.576)
    return design


def validate(mark):
    # Two strokes can share a contour, but cannot occupy the same area.
    # If two intervals exchange order their swept polygons intersect.
    for i, t in enumerate(mark):
        for u in mark[:i]:
            a, b = max(t[0], u[0]), min(t[1], u[1])
            if a >= b:
                continue

            def span(row, endpoints=(a, b)):
                return row[2:4] + (
                    (np.asarray(endpoints)[:, None] - row[0]) / (row[1] - row[0])
                ) * (row[4:] - row[2:4])

            v, w = span(t), span(u)
            if np.any(v[:, 1] > w[:, 0] + 0.0001) and np.any(w[:, 1] > v[:, 0] + 0.0001):
                raise ValueError(f"Paint overlap {i} {t} and {u}")


def pack(output):
    layouts = (main_strip(), cross_strip())
    sets = [layout.spans() for layout in layouts]
    for spans in sets:
        if len(spans) > 128:
            raise ValueError("Too many marking strokes on one strip")
        validate(spans)
        area = (
            (spans[:, 3] - spans[:, 2] + spans[:, 5] - spans[:, 4])
            * 0.5
            * (spans[:, 1] - spans[:, 0])
        )
        print(len(spans), "pieces", round(float(area.sum()), 1), "m²")
    colours = np.packbits([c for layout in layouts for c in layout.colours()], bitorder="little")
    raw = struct.pack("<8sII", b"EFINK002", *map(len, sets)) + b"".join(s.tobytes() for s in sets)
    raw += colours.tobytes()
    packed = subprocess.check_output(
        ["zstd", "-q", "-19", "-c", f"--stream-size={len(raw)}"], input=raw
    )
    output.write_bytes(packed)
    print(len(packed), "bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    pack(parser.parse_args().output)
