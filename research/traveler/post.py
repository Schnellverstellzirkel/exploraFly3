"""Refine the two lower port post edges jointly across the 30 Hz approach.

Use the survey and reference export from the same build. See post.md.
"""

import argparse
import re
import shutil
from pathlib import Path

import cv2 as cv
import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d
from scipy.spatial.transform import Rotation

from research.traveler import bond, compare, contours, eye_survey, glaze, screen

U = np.arange(301) / 50.0
OFF = np.arange(-22, 92)
FRAMES = np.arange(compare.FRAMES)
# Whole seconds and alternating poses in the only deep glance.
CHECK = (FRAMES // 30 % 3 == 1) | (
    (FRAMES >= 458) & (FRAMES <= 478) & (FRAMES % 2 == 1)
)
BASIS = screen.spline(np.eye(13), np.arange(26) * 0.2)


def unit(x):
    return x / np.linalg.norm(x, axis=-1, keepdims=True)


def dot(a, b):
    return (a * b).sum(axis=-1)


def camera(x):
    return x[..., [0, 2, 1]] * [1, -1, 1]


def chart(seed, sections):
    # The upper lip starts lifting away from the aperture above the post.
    result = []
    for curve in sections:
        line = screen.spline(curve, U)
        p = eye_survey.project(seed, camera(line))
        n = unit(np.gradient(p, axis=1)[..., ::-1] * [-1, 1])
        result.append((p, n))
    return result


def detect(y, valid, ahead=None):
    """Signed step, requiring a dark strip then recovery on the front edge."""
    s = gaussian_filter1d(y.astype("f"), 1.4 if ahead is None else 2.0, axis=-1)

    def at(j):
        return np.roll(s, -j, axis=-1)

    live = (OFF >= -15) & valid & np.roll(valid, 6, axis=-1)
    if ahead is None:
        step = at(-3) - at(3)
        rise = np.roll(maximum_filter1d(-step, 11, axis=-1), -9, axis=-1)
        live &= (OFF <= 76) & np.roll(valid, -12, axis=-1)
        live &= (step > 5) & (rise > 6) & (at(5) < 155) & (at(-5) > 110)
        score = step + 0.4 * rise
        prior = -0.4 * (OFF / (8.0 + 65.0 * np.maximum(0.0, 1.05 - U[:, None]))) ** 2
    else:
        pos, gain = ahead
        reach = OFF - np.where(gain > 15, pos, 0.0)[:, None]
        live &= (OFF <= 78) & np.roll(valid, -7, axis=-1) & (abs(reach) < 19)
        live &= (at(-5) < 191) & (at(-6) > 101) & (at(7) < 156)
        score = at(-5) - at(5)
        prior = -0.35 * (reach / 10.0) ** 2
    power = np.where(live, score, 0.0)
    position = contours.peak((power * np.exp(prior))[None], float(OFF[0]))[0][0]
    return position, power[np.arange(len(U)), (position - OFF[0]).round().astype(int)]


def below(image, end, width, i):
    # Where the old survey stops in frame, extend the search to the sill.
    # Both edges are nearly vertical here. Keep paired horizontal samples.
    rows = np.arange(4, len(image), 8)
    rows = rows[rows > end[1]]
    if end[0] < -120 or not len(rows):
        return []
    y = gaussian_filter1d(image[rows].astype("f"), 1.8, axis=-1)

    def at(j):
        return np.roll(y, -j, axis=-1)

    x = np.arange(y.shape[1])
    guess = end[0] + 54.0 - 0.22 * (rows - end[1])
    live = (x >= 8) & (x < len(x) - 70) & (abs(x - guess[:, None]) < 48.0)
    power = at(-4) - at(4) + 0.48 * (at(13) - at(6))
    a, g = contours.peak(np.where(live, power, 0.0)[None], 0.0)
    gap = x - (a[0, :, None] + width + 8)
    live = (g[0, :, None] > 35) & (abs(gap) < 20) & (at(-4) < 155) & (at(-4) > 100)
    power = (at(-5) - at(5)) * np.exp(-0.32 * (gap / 14.0) ** 2)
    b, h = contours.peak(np.where(live, power, 0.0)[None], 0.0)
    return list(zip(np.full(len(rows), i), rows, rows - end[1], a[0], g[0], b[0], h[0]))


def observe(film, plan, extend):
    samples, extra = [], []
    (p, n), (q, _) = plan
    support = [compare.support(k) for k in (135, 0)]
    for i, frame in enumerate(film):
        y = cv.transform(frame, bond.LUMA[None])
        pair = None
        row = []
        for pos, norm in plan:
            grid = (pos[i, :, None] + norm[i, :, None] * OFF[:, None] - 0.5).astype("f")
            mask = cv.remap(support[i < 135], grid, None, cv.INTER_LINEAR)
            line = cv.remap(y, grid, None, cv.INTER_LINEAR)
            pair = detect(line, mask == 255, pair)
            row.extend(pair)
        samples.append(row)
        if extend:
            extra.extend(below(y, p[i, 0], dot(q[i, 0] - p[i, 0], n[i, 0]), i))
    return np.asarray(samples).transpose(1, 0, 2), np.asarray(extra)


def observations(plan, survey, prior, extra, land):
    # The front drop is close to the window edge. The diffuse shoulder
    # falls several pixels before the trim edge. Measure that bias on the
    # old section once per station, using the calibration frames only.
    j = int(land) * 2
    location, gain = survey[j : j + 2]
    control, strength = prior[j : j + 2]
    threshold = 9 if land else 26
    use = (strength >= threshold) & ~CHECK[:, None]
    if not np.all(use.any(axis=0)):
        raise ValueError("The control film lacks coverage of the lower post")
    bias = np.nanmedian(np.where(use, control, np.nan), axis=0)
    value = location - gaussian_filter1d(bias, 2.5)
    valid = (gain >= threshold) & ((U >= 0.1) if land else True) & (U < 5.4)
    conf = np.minimum(1.0, gain / (20 if land else 65))
    expected = (valid & ~CHECK[:, None]).sum(axis=0) / np.mean(~CHECK)
    weight = conf / np.maximum(expected, 22.0) ** 0.72
    i, k = np.where(valid & (U <= 4.96))
    p, n = plan
    target = p[i, k] + value[i, k, None] * n[i, k]
    # Continue with the same shoulder correction at the bottom.
    e = extra[extra[:, 4 + j] >= (8 if land else 38)]
    points = np.column_stack((e[:, 3 + j] + (5.5 if land else 0.0), e[:, 1]))
    return (
        np.r_[i, e[:, 0].astype(int)],
        np.r_[target, points],
        np.r_[weight[i, k], np.full(len(e), 0.08)],
        np.r_[U[k], -e[:, 2] / 190.0],
    )


def axes(line):
    ray = line / line[:, 1:2]
    along = unit(np.gradient(ray, axis=0))
    return 0.001 * np.stack((ray, np.cross(along, [0.0, -1.0, 0.0]), -along), 1)[:4]


def update(line, offsets):
    new = line.copy()
    new[:4] += np.einsum("ijk,ij->ik", axes(line), offsets.reshape(4, 3))
    return new


class Edge:
    def __init__(self, seed, line, samples, test):
        i, xy, w, u = samples
        keep = CHECK[i] == test
        if not test:
            keep &= (u < 0) | (np.rint(u * 50) % 4 == 0)
        self.i, self.xy, self.w = i[keep], xy[keep], w[keep]
        self.line, self.seed = line, seed
        self.r = Rotation.from_rotvec(seed[:, 6:9]).as_matrix() @ camera(np.eye(3)).T
        self.s = np.clip(
            u[keep, None] * 5 + np.arange(-7, 8), 0, len(BASIS) - 2
        ).astype(int)

    def linearize(self, offsets):
        # Reassociate against the nearest projected chord. Use the true
        # readout for correspondence and hold it fixed in the Jacobian.
        line = update(self.line, offsets)
        nodes = eye_survey.project(self.seed, camera(BASIS @ line))
        f = self.i[:, None]
        a = nodes[f, self.s]
        b = nodes[f, self.s + 1] - a
        d = self.xy[:, None] - a
        # Extrapolate the incoming tangent a short way toward the sill.
        t = np.clip(dot(d, b) / dot(b, b), np.where(self.s == 0, -5.0, 0.0), 1.0)
        delta = d - t[..., None] * b
        # Both adjoining chords can land on their common endpoint.
        # Prefer the first one consistently across rounding differences.
        pick = (np.arange(len(self.i)), np.argmin(dot(delta, delta).round(9), axis=1))
        k = self.s[pick]
        n = unit(b[pick][..., ::-1] * [-1.0, 1.0])
        c = BASIS[k] + t[pick][:, None] * (BASIS[k + 1] - BASIS[k])
        r = self.r[self.i]
        x = np.einsum("ijk,ik->ij", r, c @ line) + self.seed[self.i, 9:12]
        v = np.column_stack((n, -dot(n, x[:, :2]) / x[:, 2]))
        g = np.einsum("ij,ijk->ik", v, r) * (eye_survey.F / x[:, 2:])
        jac = np.einsum("ik,jlk->ijl", g, axes(self.line)) * c[:, :4, None]
        return jac.reshape(-1, 12), dot(delta[pick], n)


def regularize(v, lines):
    # Millimetre priors. Keep the two edges on one curved support and
    # taper the correction into the unchanged upper sections.
    h = v.reshape(2, 4, 3)
    c = np.zeros((2, 6, 3))
    c[:, :4] = h
    side = update(lines[0], h[0])
    trim = update(lines[1], h[1])
    right = unit(np.array([0.9933, 0.0843, 0.0793]))
    residuals = [
        h[:, :, 0] / [28.0, 30.0, 22.0, 13.0],
        h[:, :, 1] / [24.0, 7.0, 4.0, 2.0],
        h[:, :, 2] / [22.0, 16.0, 7.0, 4.0],
        np.diff(c[:, :, 0], n=2, axis=1) / 6.0,
        (h[0] - h[1]) / [5.0, 3.0, 5.0],
        np.diff(c[:, :, 1], n=2, axis=1) / [18.0, 6.0, 3.0, 1.0],
        # Soft bound from the port wall and rail of the sliding canopy.
        ((side[:2] @ right) * 1000.0 + [303.0, 282.0]) / [8.0, 14.0],
        np.diff(side[:6], n=2, axis=0) * [74.0, 65.0, 45.0],
        np.diff(trim[:6], n=2, axis=0) * [74.0, 65.0, 45.0],
    ]
    return np.concatenate([r.ravel() for r in residuals]) * 1.6


def fit(edges):
    v = np.zeros(24)
    lines = [edge.line for edge in edges]
    p = regularize(v, lines)
    a = np.stack([regularize(e, lines) - p for e in np.eye(24)], axis=1)
    for it in range(16):
        h = a.T @ a
        rhs = -a.T @ (a @ v + p)
        scale = max(1.3, 18.0 / (it + 1) ** 1.5)
        for k, edge in enumerate(edges):
            sel = slice(12 * k, 12 * (k + 1))
            j, e = edge.linearize(v[sel])
            w = edge.w * (1.0 if k == 0 else 0.48) / np.sqrt(1.0 + (e / scale) ** 2)
            h[sel, sel] += (j.T * w) @ j
            rhs[sel] += j.T @ (w * e)
        step = np.linalg.solve(h, rhs)
        v += 0.85 * step
        if abs(step).max() < 0.003:
            break
    return v.reshape(2, 12)


def stage(dest, sections, track, lines, solved):
    """Emit the normal, knots and header anchors. Leave the live assets alone."""
    dest.mkdir(exist_ok=True, parents=True)
    file = sections.read_text()
    x, y, z = glaze.lip_normal(lines[0], sections)
    if "lipNormal{" not in file:
        file = file.replace(
            "constexpr V3 side[]",
            (
                "// Fitted normal at the turned lip, before the independent lower post fit.\n"
                f"constexpr V3 lipNormal{{{x}, {y}, {z}}};\nconstexpr V3 side[]"
            ),
        )
    out = {k: screen.section(k, sections) for k in ("side", "trim", "seal", "flange")}
    for key, line, v in zip(("side", "trim"), lines, solved, strict=True):
        out[key][:4] = update(line, v)[:4].round(7)
        values = "".join(
            f"    {{{x:.7f}, {y:.7f}, {z:.7f}}},\n" for x, y, z in out[key]
        )
        file = re.sub(
            rf"constexpr V3 {key}\[\]\{{[^;]*;",
            f"constexpr V3 {key}[]{{\n{values}}};",
            file,
        )
    (dest / "traveler_sections.inc").write_text(file)
    np.savez(dest / "profiles.npz", **{k: camera(v) for k, v in out.items()})
    shutil.copyfile(track, dest / "kerrville.track")


def run(args):
    cv.setNumThreads(1)
    seed = np.fromfile(args.track, "<f4").astype(float).reshape(compare.FRAMES, 16)
    lines = (
        screen.section("side", args.sections),
        screen.section("trim", args.sections)[:13],
    )
    plan = chart(seed, (glaze.lip(args.sections), lines[1]))
    if args.cache and args.cache.exists():
        with np.load(args.cache) as data:
            survey, control, extra = [data[k] for k in ("survey", "control", "extra")]
    else:
        survey, extra = observe(compare.film(args.reference, 118), plan, True)
        control, _ = observe(bond.export(args.before), plan, False)
        if args.cache:
            np.savez_compressed(args.cache, survey=survey, control=control, extra=extra)
    samples = [
        observations(edge, survey, control, extra, i) for i, edge in enumerate(plan)
    ]
    edges = [Edge(seed, line, s, False) for line, s in zip(lines, samples)]
    solved = fit(edges)
    for k, name in enumerate(("aperture", "liner")):
        edge = Edge(seed, lines[k], samples[k], True)
        print(name, "check N", len(edge.i), "normal residual p50, p90 px")
        for v in (np.zeros(12), solved[k]):
            _, e = edge.linearize(v)
            print(np.percentile(abs(e), [50, 90]).round(3))
    stage(args.stage, args.sections, args.track, lines, solved)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("before", type=Path)
    parser.add_argument("sections", type=Path, help="Pre-fit traveler_sections.inc")
    parser.add_argument("stage", type=Path)
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    parser.add_argument(
        "--cache", type=Path, help="Optional observations for this exact input set"
    )
    run(parser.parse_args())
