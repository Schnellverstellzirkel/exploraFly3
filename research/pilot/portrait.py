"""Cook a head and physical hair clumps in eye-centred millimetres.

The reference scaffold determines strand roots, curve frames and topology once.
The face fit can move a root without changing which incoming light sample belongs
to which vertex. Right, up, forward here is the front-facing portrait chart.
"""

import argparse
import struct
from pathlib import Path

import numpy as np


def acquire():
    raw = np.load("head1.npz")
    p = raw["p"][:, [0, 2, 1]] * [-1, 1, 1]
    f = raw["f"]
    n = raw["n"][:, [0, 2, 1]] * [-1, 1, 1]
    return p, n, f


SKIN, HAIR, EYE = 19, 20, 32
TAU = np.pi * 2


def unit(p):
    return p / np.maximum(np.linalg.norm(p, axis=-1, keepdims=True), 1.0e-12)


def dot(a, b):
    return (a * b).sum(-1)


def s(a, b, x):
    t = ((x - a) / (b - a)).clip(0, 1)
    return t * t * (3.0 - 2.0 * t)


def gaussian(x):
    return np.exp(-x * x)


def lerp(a, b, u):
    return a + (b - a) * u[..., None]


def cross(p, f):
    a, b, c = p[f].transpose(1, 0, 2)
    return np.cross(b - a, c - a)


def normal(p, f):
    w = cross(p, f)
    out = np.zeros_like(p)
    for indices in f.T:
        np.add.at(out, indices, w)
    return unit(out)


def features(p):
    x, y, z = p.T
    r = abs(x)
    front = s(-55, -27, z)
    temple = s(-59, -16, z)
    # Back of the neck to the part over the ears, then the corners of the forehead.
    line = -74 + 87 * s(-145, -73, z) + 20 * temple + 34 * s(-24, 17, z)
    line -= 11 * s(58, 74, r) * temple
    line += 1.9 * np.sin(x * 0.15 + z * 0.067) + 1.4 * np.sin(0.29 * z - 0.3 * x)
    scalp = y - line
    # Beard follows the mandible, thin over the cheekbones and fuller at the chin.
    sideburn = s(43, 70, r) * s(-66, -42, z)
    jaw = -95 + 36 * s(11, 65, r) + 18 * sideburn + 5 * s(-22, -45, z)
    edge = jaw - y
    extent = s(-69, -41, z) * s(-147, -119, y)
    beard = s(-4, 8, edge) * extent
    full = s(-3, 19, edge) * extent
    browDist = y - (14.5 + 4.4 * gaussian((r - 35) / 15) - 9 * s(40, 61, r))
    brow = gaussian(browDist / (1.9 + 2.7 * s(62, 23, r))) * s(9, 17, r) * s(61, 50, r) * front
    moustache = (
        gaussian((y + 59.5 + 9.3 * (r / 28) ** 2) / 3.35) * s(31, 21, r) * s(-1, 9, r) * s(8, 19, z)
    )
    return scalp, beard, full, brow, moustache


def face(p, q, style):
    v = q.copy()
    # Align the bottom of the neck with a suit collar. Do not deform the jaw.
    x, y, z = q.T
    low = s(-101, -131, y) * s(-15, -46, z)
    v[:, 2] += low * (0.25 * (-94 - z) + 4)
    v[:, 0] *= 1 - 0.12 * low
    scalp, beard, full, brow, stache = features(p)
    radial = unit((p - [0.0, 22.0, -78]) * [1.12, 1.0, 0.87])
    lift = np.sin(x * 0.12 + y * 0.21) * np.sin(z * 0.13 - y * 0.08) + 0.6 * np.cos(
        0.17 * x - 0.13 * z
    )
    depth = 12.0 + 12 * s(-55, 18, z) + 13 * s(4, 73, y) + 5.0 * lift
    volume = s(-5, 21, scalp) * depth * style["curls"]
    volume *= 0.60 + 0.40 * s(-164, -104, z)
    v += radial * volume[:, None]
    v += s(10, 38, scalp)[:, None] * s(36, 87, y)[:, None] * style["curls"] * [0.0, 6.0, 11.0]
    flow = unit((p - [0.0, -50.0, -50.0]) * [0.97, 1.0, 0.6])
    v += flow * (full * style["beard"] * (3.7 + 6.6 * s(-79, -114, y)))[:, None]
    skin = paint(p, style, brow, stache)
    keratin = np.asarray(style["keratin"])
    shade = 0.50 + 0.33 * s(-110, 90, y) + 0.12 * lift
    beardMix = 1.0 - (1.0 - beard * 0.984) * (1.0 - s(-9, 6, scalp))
    return v, lerp(skin, keratin * shade[:, None], beardMix), radial, flow


def paint(p, style, brow, stache):
    x, y, z = p.T
    r = abs(x)
    mouth = s(9, 23, z) * s(26, 18, r)
    lip = gaussian((y + 72.0) / 7.2) * mouth
    eye = gaussian((r - 32) / 17.0) * gaussian((y - 0.6) / 10.5) * s(-5, 10, z)
    red = gaussian((y + 29) / 21) * s(2, 12, z)
    skin = style["skin"] * (1.0 + red[:, None] * [0.06, -0.035, -0.04])
    skin = lerp(skin, skin * [1.0, 0.69, 0.99], lip)
    skin *= (1.0 - 0.14 * eye - 0.83 * mouth * gaussian((y + 72.0) / 1.5))[:, None]
    if "tint" in style:
        skin = style["tint"](skin)
    return skin * (1.0 - 0.64 * brow - 0.17 * stache)[:, None]


def lids(p, q):
    # A perspective fit alone can drive the lower lids through the globe.
    # Preserve the globe and tarsal plate together near each aperture and
    # blend only toward the bony margins.
    fixed = q.copy()
    glints = []
    for side in (-1, 1):
        centre = np.array([32.0 * side, 0.0, 0.0])
        x, y, z = (p - centre).T
        r = np.sqrt((x * 0.81) ** 2 + y * y + (0.75 * (z - 10)) ** 2)
        shift = (q - p)[(r < 10) & (z > 6)].mean(0)
        rigid = centre + shift
        w = s(20, 8.5, r)
        u = gaussian(x / 13) * gaussian((z - 10) / 9.0)
        v = p + shift
        v[:, 1] += u * (-0.6 * s(0.0, 2.0, y) + 1.4 * s(0.0, -4.0, y)) * s(12.0, 6.0, abs(y))
        v[:, 2] += u * s(0, 7, z) * gaussian((y + 5) / 3.0) * 0.8
        fixed = lerp(fixed, v, w)
        glints.append(rigid)
    return fixed, glints


def cranium(p, v, c, f, skin):
    # Cut the occiput obliquely to keep the underside of the jaw. Seal
    # the loop with a round cap inside the upper cervical joint. Samples
    # on either side of the joint never interpolate across a rigid chin.
    d = p[:, 1] + 132.0 + 0.472 * p[:, 2]
    selected = f[d[f].mean(axis=-1) > 0.0]
    edges = np.vstack([selected[:, [0, 1]], selected[:, [1, 2]], selected[:, [2, 0]]])
    _, where, count = np.unique(
        np.sort(edges, axis=1), axis=0, return_index=True, return_counts=True
    )
    boundary = edges[where[count == 1]]
    rim = dict(boundary)
    assert len(rim) == len(boundary)
    ring = [int(boundary[0, 0])]
    while rim[ring[-1]] != ring[0]:
        assert len(ring) < len(rim)
        ring.append(rim[ring[-1]])
    assert len(ring) == len(rim)
    ring = np.array(ring)
    m = len(ring)
    t = np.arange(m)
    center = np.array([0.0, -87.0, -87.0])
    lower = unit(np.array([0.0, -1.0, -0.48]))
    capskin = np.asarray(skin) * 0.72

    # Uniformly smooth knots on the hidden rim, leaving lip and ear creases intact.
    def roundcap(pts):
        r = pts[ring]
        for j in range(3):
            r = 0.5 * r + 0.25 * (np.roll(r, 1, axis=0) + np.roll(r, -1, axis=0))
        return np.vstack(
            [
                pts,
                center + 0.78 * (r - center) + lower * 9,
                center + 0.44 * (r - center) + lower * 13,
                center + lower * 15,
            ]
        )

    n = len(p)
    new = [selected]
    for a, b in [(ring, n + t), (n + t, n + m + t)]:
        new += [np.c_[a, b, np.roll(a, -1)], np.c_[np.roll(a, -1), b, np.roll(b, -1)]]
    new.append(np.c_[b, 0 * t + n + 2 * m, np.roll(b, -1)])
    shade = np.vstack([c, 0.55 * c[ring] + 0.45 * capskin, np.tile(capskin, (m + 1, 1))])
    return roundcap(p), roundcap(v), shade, np.vstack(new), selected


class Portrait:
    def __init__(self):
        self.parts = []
        self.r = np.random.default_rng(411)

    def mesh(self, p, n, f, c, material):
        self.parts.append((p, n, f, c, material))

    def globe(self, centre):
        # Clipped behind the orbital walls. Preserve a forward-facing corneal dome.
        a = np.arange(28)[None, :] * TAU / 28
        b = np.linspace(0.09, 2.1, 14)[:, None]
        n = np.stack(
            (np.sin(b) * np.cos(a), np.sin(b) * np.sin(a), np.cos(b) + 0 * a), axis=2
        ).reshape(-1, 3)
        idx = np.arange(len(n)).reshape(-1, 28)
        a, b = idx[:-1].ravel(), np.roll(idx[:-1], -1, axis=1).ravel()
        i = idx[0]
        f = np.vstack(
            (
                np.c_[a, a + 28, b],
                np.c_[b, a + 28, b + 28],
                np.c_[i * 0 + len(n), i, np.roll(i, -1)],
            )
        )
        n = np.vstack((n, [0.0, 0.0, 1.0]))
        self.mesh(centre + n * 11.12, n, f, (n + 1) * 0.5, EYE)

    def fibre(self, paths, radius, albedo):
        # Parallel transport along each curve. Thin points turn more quickly than
        # thick clumps. Radius stays inside the local radius of curvature.
        count, L, _ = paths.shape
        tangent = unit(np.gradient(paths, axis=1))
        x = np.empty_like(tangent)
        x[:, 0] = unit(
            np.cross(
                tangent[:, 0],
                np.where(np.abs(tangent[:, 0, 0:1]) < 0.75, [1.0, 0.0, 0.0], [0.0, 1.0, 0.0]),
            )
        )
        for j in range(1, L):
            a, b = tangent[:, j - 1], tangent[:, j]
            x[:, j] = unit(
                x[:, j - 1] - (a + b) * (dot(x[:, j - 1], b) / (1.0 + dot(a, b)))[:, None]
            )
        y = np.cross(tangent, x)
        phi = np.arange(3)[None, None, :, None] * TAU / 3
        n = x[:, :, None, :] * np.cos(phi) + y[:, :, None, :] * np.sin(phi)
        step = np.linalg.norm(np.diff(paths, axis=1), axis=2)
        ds = np.minimum(np.c_[step, step[:, -1]], np.c_[step[:, 0], step])
        radius = np.minimum(radius, 0.42 * ds)
        pos = paths[:, :, None, :] + radius[:, :, None, None] * n
        idx = np.arange(L * count * 3).reshape(count, L, 3)[:, :-1]
        a, b = idx.ravel(), np.roll(idx, -1, axis=-1).ravel()
        f = np.stack((np.c_[a, b, a + 3], np.c_[a + 3, b, b + 3]), axis=1).reshape(-1, 3)
        self.mesh(
            pos.reshape(-1, 3),
            n.reshape(-1, 3),
            f,
            np.broadcast_to(albedo[:, None, None, :], n.shape).reshape(-1, 3),
            HAIR,
        )

    def roots(self, count, v, f, density):
        # Area-weighted root distribution on the same *undeformed* triangles.
        w = np.linalg.norm(cross(self.reference, f), axis=1) * density[f].mean(axis=1)
        ids = f[self.r.choice(len(f), count, p=w / w.sum())]
        bary = self.r.dirichlet([1.0, 1.0, 1.0], count)

        def interp(values):
            return np.einsum("ni,nij->nj", bary, values[ids])

        return interp(v), interp

    def coils(self, count, L, v, f, radial, style, fine):
        p = self.reference
        scalp = features(p)[0]
        density = s(-1.0, 15.0, scalp) * (0.49 + 0.51 * s(-109, -4, p[:, 2]))
        start, interp = self.roots(count, v, f, density)
        axis = unit(interp(radial))

        def rand():
            return self.r.random((count, 1))

        x = unit(np.cross(axis, self.r.normal(size=axis.shape)))
        y = np.cross(axis, x)
        spin = np.where(rand() < 0.5, -1.0, 1.0)
        t = np.linspace(0, 1, L)[None, :]
        phase = spin * t * TAU * (0.86 + 0.68 * rand())
        size = (4.0 + 4.4 * rand()) * style["curls"] * (1.0 + 0.11 * fine)
        span = size * (0.35 + 0.66 * np.sin(2.6 * t))
        h = -3.0 + (0.95 + rand() + 0.48 * fine) * size * t + size * np.sin(np.pi * t) * 0.46
        h += (0.52 * np.sin(phase)) * size
        end = np.sin(phase) * span
        along = np.cos(phase) * span + t * (rand() - 0.5) * size * 2.0
        paths = (
            start[:, None, :]
            + axis[:, None, :] * h[..., None]
            + x[:, None, :] * along[..., None]
            + y[:, None, :] * end[..., None]
        )
        fade = 1.0 - 0.82 * s(0.58, 1.0, t)
        width = (1.03 + 1.33 * rand()) * fade * (0.35 if fine else 1.0)
        self.fibre(paths, width, style["keratin"] * (0.76 + 1.84 * rand()))

    def whiskers(self, count, v, f, flow, style, kind):
        scalp, beard, _, brow, stache = features(self.reference)
        start, interp = self.roots(count, v, f, [beard * (scalp < 0), brow**2, stache**2][kind])
        x, _, _ = interp(self.reference).T
        side = np.sign(x)
        if kind == 0:
            n = unit(interp(flow))
            d = unit(n * [0.23, 0.21, 0.24] + [0.0, -0.86, 0.0])
            wind = 0.43
            scale = 4.5 * style["beard"]
        elif kind == 1:
            n = np.broadcast_to([0.0, 0.0, 1.0], start.shape)
            d = unit(np.c_[side, 0.42 - 0.86 * s(19, 54, abs(x)), 1.0 - 0.7 * s(14, 32, abs(x))])
            wind = 0.18
            scale = 5.0
        else:
            n = np.broadcast_to([0.0, 0.0, 1.0], start.shape)
            d = unit(np.c_[0.5 * side, side * 0.0 - 1.0, side * 0.0 + 0.55])
            wind = 0.29
            scale = 3.0
        a = self.r.random((count, 1))
        travel = (0.59 + 0.69 * a) * scale
        bent = unit(d + wind * unit(self.r.normal(size=d.shape)))
        root = start - 1.6 * n
        tip = start + bent * travel + 0.65 * n
        middle = (root + tip) * 0.5 + (n * 0.16 + d * 0.09) * travel
        paths = np.stack((root, middle, tip), axis=1)
        width = (0.36 + 0.24 * a) * [0.73, 0.62, 0.18] * [1.0, 0.69, 0.61][kind]
        self.fibre(paths, width, style["keratin"] * (0.85 + 1.87 * self.r.random((count, 1))))

    def neck(self, style):
        # A separate cervical surface joins the skull to the collar. Each
        # ring is perpendicular to the actual lower neck bone in the shader.
        level = np.array([-176, -159, -144, -136, -128, -120, -106, -90, -75, -62, -50, -36, -20])
        radius = np.array(
            [35.0, 48.0, 55.0, 56.0, 55.0, 52.0, 50.0, 49.0, 50.0, 52.0, 54.0, 54.0, 37.0]
        )[:, None]
        angle = np.arange(36) * TAU / 36
        y = np.broadcast_to(level[:, None], (len(level), 36))
        fold = gaussian((abs(np.sin(angle)) - 0.64 - 0.32 * s(-146.0, -56.0, y)) / 0.15)
        rr = radius + fold * 2.7
        x = rr * np.sin(angle)
        z = (
            -81.0
            + np.cos(angle) * (1.02 * rr)
            + 3.0 * np.cos(angle) ** 4 * gaussian((y + 117.0) / 14.0)
        )
        v = np.stack((x, y, z), axis=-1).reshape(-1, 3)
        idx = np.arange(len(v)).reshape(len(level), 36)
        a, b = idx[:-1].ravel(), np.roll(idx[:-1], -1, axis=1).ravel()
        f = np.vstack((np.c_[a, b, a + 36], np.c_[b, b + 36, a + 36]))
        c = (0.88 + 0.03 * fold).reshape(-1, 1) * style["skin"]
        self.mesh(v, normal(v, f), f, c, 33)

    def grow(self, p, q, f, style):
        self.reference = p
        q, eyes = lids(p, q)
        v, c, radial, flow = face(p, q, style)
        local, solid, shade, skull, surface = cranium(p, v, c, f, style["skin"])
        pick, ff = np.unique(skull, return_inverse=True)
        ff = ff.reshape(-1, 3)
        # Split normals on sharp inturned edges, notably at the closed lip seam.
        nn = normal(solid[pick], ff)
        local = local[pick]
        hard = dot(unit(cross(local, ff)), normal(local, ff)[ff].sum(1)) < 0.55
        splits = ff[hard]
        flat = np.repeat(unit(cross(solid[pick], splits)), 3, axis=0)
        ff[hard] = len(pick) + np.arange(splits.size).reshape(-1, 3)
        idx = np.r_[pick, pick[splits.ravel()]]
        self.mesh(solid[idx], np.vstack((nn, flat)), ff, shade[idx], SKIN)
        self.neck(style)
        for centre in eyes:
            self.globe(centre)
        self.coils(377, 17, v, surface, radial, style, False)
        self.coils(161, 13, v, surface, radial, style, True)
        for k, count in enumerate([1140, 234, 244]):
            self.whiskers(count, v, surface, flow, style, k)

    def pack(self, path):
        records = []
        faces = []
        first = 0
        for p, n, f, c, material in self.parts:
            # Hundredths of a millimetre. Normals and albedo are stored separately.
            def aircraft(v):
                return v[:, [0, 2, 1]] * [-1, 1, 1]

            q = np.rint(aircraft(p) * 100)
            sn = np.rint(aircraft(n) * 32767)
            rgb = np.rint(255 * np.sqrt(np.clip(c, 0.0, 1.0)))
            values = np.empty(
                len(q),
                dtype=[("pos", "<i2", 3), ("dir", "<i2", 3), ("base", "u1", 3), ("mat", "u1")],
            )
            values["pos"] = q
            values["dir"] = sn
            values["base"] = rgb
            values["mat"] = material
            assert np.isfinite(c).all() and (abs(q) < 32767).all()
            assert np.all(np.abs(np.linalg.norm(sn, axis=-1) - 32767) < 2.0)
            signed = dot(cross(q, f), sn[f].sum(1))
            assert np.all(signed > 0), "Folded or collapsed triangle"
            print(
                material,
                len(q),
                len(f),
                "inverted",
                (signed < 0).sum(),
                "zero",
                (signed == 0).sum(),
                np.round(p.min(0)),
                np.round(p.max(0)),
            )
            records.append(values.tobytes())
            faces.append(f + first)
            first += len(q)
        assert first <= 65535
        f = np.vstack(faces)
        with open(path, "wb") as stream:
            stream.write(struct.pack("<8sII", b"EFHEAD01", first, len(f)))
            stream.writelines(records)
            stream.write(f.astype("<u2").tobytes())
        print(path, first, len(f))


def build(path, q=None, **args):
    style = {
        "skin": [0.435, 0.220, 0.128],
        "keratin": [0.021, 0.010, 0.006],
        "beard": 0.66,
        "curls": 0.76,
    }
    style.update(args)
    p, _, f = acquire()
    skull = Portrait()
    skull.grow(p, p if q is None else q, f, style)
    skull.pack(path)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("out", type=Path)
    build(cli.parse_args().out)
