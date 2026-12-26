#!/usr/bin/env python3
"""Build and validate the low-altitude survey. See FARMS.md for provenance."""
from pathlib import Path
import math
import struct
import sys

import numpy as np
from shapely import LineString, Point, Polygon
import shapely as sh

from paddocks import (ROOT, ORIGIN, Survey, left, lengths, paddocks, rectangle, silage)


def barriers():
    objects = []
    with Path(".cache/lanes/low/barriers.tsv").open() as source:
        for line in source:
            count = int(line.split()[-1])
            objects.append(LineString([list(map(float, next(source).split())) for _ in range(count)]))
    return sh.union_all(objects)


def envelope(centres):
    lines = ['#pragma once', '#include "villages_clearance.hpp"', '#include <array>', '',
             'namespace fly::plots {',
             '// Generated from the same NIBIO and Kartverket inputs as the fence survey.',
             '// Regenerate using research/plots/facilities.py. See research/plots/FARMS.md.',
             'struct BaleStack {',
             '    double x, y, angle;',
             '    int columns, rows;',
             '};', '',
             'inline constexpr double interval = 1.34;',
             f'inline constexpr std::array<BaleStack, {len(centres)}> stacks{{{{']
    for (x, y), phi, cols, rows, *_ in centres:
        lines.append(f'    {{{x}, {y}, {phi:.12f}, {cols}, {rows}}},')
    lines.extend(['}};', '',
                  'inline std::span<const village::Enclosure> enclosures() {',
                  '    static constexpr auto bounds = [] {',
                  '        std::array<village::Enclosure, stacks.size()> result{};',
                  '        for (std::size_t i = 0; i < stacks.size(); ++i) {',
                  '            const auto &s = stacks[i];',
                  '            result[i] = {s.x, s.y, s.angle, s.columns * interval + .35,',
                  '                         s.rows * interval + .35, 2, 1};',
                  '        }',
                  '        return result;',
                  '    }();',
                  '    return bounds;',
                  '}',
                  '} // namespace fly::plots', ''])
    return '\n'.join(lines)


def destination(path, data):
    part = path.with_suffix(path.suffix + ".part")
    if isinstance(data, bytes):
        part.write_bytes(data)
    else:
        part.write_text(data)
    part.replace(path)


def serial(fields):
    payload = bytearray()
    for label, poles, _, opened in fields:
        payload.extend(struct.pack("<IHH", label, len(poles), int(opened)))
        positions = (poles - ORIGIN)*16
        assert np.all((positions >= 0) & (positions < 65536) & (positions == np.rint(positions)))
        payload.extend(positions.astype("<u2").tobytes())
    checksum = 2166136261
    for byte in payload:
        checksum = ((checksum ^ byte)*16777619) & 0xffffffff
    return struct.pack("<4sIII", b"EFPF", 1, len(fields), checksum) + payload


def main():
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT
    directory.mkdir(exist_ok=True, parents=True)
    survey = Survey()
    barrier = barriers()
    fields = list(paddocks(survey))
    if not fields:
        raise ValueError("No accessible enclosed fields")
    solids = [Polygon(p) for _, p, _, _ in fields]
    storage = list(silage(survey, solids))
    paths, obstacles, clearances = [], [], []
    supports = []
    min_road = min_house = min_route = min_trunk = min_barrier = math.inf
    post_sum = gate_count = bales = 0
    for label, poles, road, opened in fields:
        field = Polygon(poles)
        z = survey.mesh(poles)
        a, b = poles[-1], poles[0]
        u = (b-a)/np.linalg.norm(b-a)
        n = left(u)
        gate = (a+b)*.5
        inside = gate+n*3.1
        # The wheel centreline meets only the intended road. A 2.6 m wide
        # tractor track fits through the opening, including clearance.
        centre = LineString([road, gate, inside])
        approach = centre.buffer(1.3, cap_style="flat")
        step = sh.get_coordinates(sh.segmentize(centre, .5))
        if (not survey.trunk_clear(step, 1.85) or not Point(inside).within(field) or
                survey.buildings.distance(approach) < .55 or barrier.distance(approach) < .6 or
                survey.road.intersects(LineString([gate, inside]))):
            raise ValueError(f"Inaccessible gate at {gate}")
        stance = LineString(poles)
        if approach.distance(stance) < .3:
            raise ValueError("Gate path conflicts with fence")
        if not (np.all(lengths(poles) >= 3.) and np.all(lengths(poles) <= 6.) and
                4.38 < np.linalg.norm(b-a) < 4.56):
            raise ValueError("Unsuitable post spacing")
        joins = sh.get_parts(centre.intersection(survey.road))
        if len(joins) != 1 or joins[0].distance(Point(road)) > .01:
            raise ValueError("Gate path intersects another road")
        for p, q in ((road, gate), (gate, inside)):
            paths.append(f"{p[0]:.4f}\t{p[1]:.4f}\t{q[0]:.4f}\t{q[1]:.4f}\t2.600\ttrack\n")
        gate_end = a + n * np.linalg.norm(b-a) if opened else b
        if opened and LineString([a, gate_end]).distance(centre) < 1.7:
            raise ValueError("Gate leaf obstructs approach")
        obstacles.append(f"{a[0]}\t{a[1]}\t{gate_end[0]}\t{gate_end[1]}\t{z[-1]:.4f}\t{z[0]:.4f}\tgate\n")
        for j, (p, q) in enumerate(zip(poles, poles[1:])):
            obstacles.append(f"{p[0]}\t{p[1]}\t{q[0]}\t{q[1]}\t{z[j]:.4f}\t{z[j+1]:.4f}\tfence\n")
        # Ground clearance of the lower wire, with an explicit 26 mm sag
        # allowance. Extra margin covers thinner, less displaced ground LODs.
        for t in np.linspace(0., 1., 19):
            g = survey.mesh((1-t)*poles[:-1] + t*poles[1:])
            supports.extend((1-t)*z[:-1] + t*z[1:] + .6 - g - .104*t*(1.-t))
        min_road = min(min_road, stance.distance(survey.road))
        min_house = min(min_house, stance.distance(survey.buildings))
        min_barrier = min(min_barrier, stance.distance(barrier))
        min_route = min(min_route, approach.distance(stance))
        samples = sh.get_coordinates(sh.segmentize(stance, .25))
        d, j = survey.trees.query(samples, k=3)
        min_trunk = min(min_trunk, float(np.min(d-survey.seed[j, 3])))
        print(f"AR50 {label}, gate {gate}, road {road.round(2)}, open {opened}, "
              f"{field.area:.0f} m², {stance.length:.1f} m wire run, {len(poles)} posts")
        gate_count += int(opened)
        post_sum += len(poles)
    if np.min(supports) < .3 or min_barrier < 1. or min_road < 1.5 or min_house < .6:
        raise ValueError(f"Fence clearance failure {min_barrier} {min_road} {min_house} {min(supports)}")
    for centre, angle, cols, rows, access, barn in storage:
        length, width = 1.34*cols+.35, 1.34*rows+.35
        footprint = rectangle(*centre, angle, length, width)
        clearances.append(f"{centre[0]}\t{centre[1]}\t{angle:.12f}\t{length:.3f}\t{width:.3f}\t2\n")
        if (not survey.arable.contains(footprint) or
                footprint.distance(survey.road) < 3.2 or
                footprint.distance(survey.buildings) < 4 or
                footprint.distance(barrier) < 2):
            raise ValueError("Silage clearance failure")
        u = np.array([math.cos(angle), math.sin(angle)])
        for k in range(rows):
            p = centre + left(u)*(k-.5*(rows-1))*1.34
            a, b = p-u*(cols-1)*.67, p+u*(cols-1)*.67
            z0, z1 = survey.mesh([a, b])
            obstacles.append(f"{a[0]}\t{a[1]}\t{b[0]}\t{b[1]}\t{z0:.4f}\t{z1:.4f}\tbales\n")
            bales += cols
        print(f"Bales {centre}, {cols} × {rows}, barn {barn[:2].round(1)}, access {access.round(1)}")
    print(f"{post_sum} poles, {len(fields)} gates ({gate_count} open), {bales} bales")
    print(f"Smallest gaps to carriageway {min_road:.2f} m, "
          f"buildings {min_house:.2f} m, gate paths {min_route:.2f} m, "
          f"tree boles {min_trunk:.2f} m, barriers {min_barrier:.2f} m")
    print("Lower wire clearance percentiles", np.round(np.percentile(supports, [0, 5, 50, 95, 100]), 3))
    for file, value in (("olden.farms", serial(fields)), ("fences.tsv", "".join(obstacles)),
                        ("gatepaths.tsv", "".join(paths)), ("bales.tsv", "".join(clearances)),
                        ("plots_enclosures.hpp", envelope(storage))):
        destination(directory / file, value)


if __name__ == "__main__":
    main()
