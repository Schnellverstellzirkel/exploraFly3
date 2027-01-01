"""Bake the single-shell cabin header from the staged survey."""

import argparse
import shutil
import struct
import subprocess
from pathlib import Path

import numpy as np
import sheet
from fit_rig import physical
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import Rotation

# Control points from the liner's silhouette and depth solve. Units image px/metres.
edge = np.array(
    [
        [121, -298, 0.305],
        [334, 0, 0.351],
        [425, 96, 0.413],
        [516, 126, 0.446],
        [651, 101, 0.475],
        [854, 20, 0.512],
        [1105, -73, 0.539],
        [1670, -212, 0.555],
    ],
    dtype=float,
)
# Bearings of the exposed bolt ends. The last comes from the independent tracker.
mount = np.array(
    [[238.6, 99.4, 0.365], [832, 126, 0.516], [1029, 52, 0.526], [1229.5, -4.8, 0.540]]
)


def project(p):
    return p[:, :2] * (1575 / p[:, 2:]) + [960, 540]


def world(p):
    return np.column_stack(((p[:, :2] - [960, 540]) * p[:, 2:] / 1575, p[:, 2]))


def arc(x, div):
    tangent = np.gradient(x, axis=0)
    tangent[[0, -1]] *= 0.5
    return CubicHermiteSpline(np.arange(len(x)), x, tangent)(
        np.arange((len(x) - 1) * div + 1) / div
    )


def connect(a, b):
    count = max(
        1,
        int(
            np.ceil(
                np.linalg.norm(project(np.stack((a, b)))[0] - project(np.stack((a, b)))[1]) / 26
            )
        ),
    )
    return np.linspace(a, b, count + 1)[1:-1]


def outline(cache):
    p = {k: v.round(7) for k, v in np.load(cache / "profiles.npz").items()}
    lower = arc(p["flange"], 5)
    side = arc(p["trim"][: len(p["side"])], 5)
    upper = arc(world(edge).round(9), 9)
    end = p["trim"][-3:]
    # Stitch the hidden intervals in physical 3D.
    return (
        lower,
        upper,
        np.vstack(
            (
                lower,
                connect(lower[-1], end[-1]),
                arc(end, 7)[::-1],
                connect(end[0], upper[-1]),
                upper[::-1],
                connect(upper[0], side[-1]),
                side[::-1],
                connect(side[0], lower[0]),
            )
        ),
    )


def nearest(x, profile):
    a = profile[:-1]
    d = np.diff(profile, axis=0)
    v = x[:, None, :] - a
    t = np.clip(sheet.dot(d, v) / sheet.dot(d, d), 0.0, 1.0)
    return np.min(np.linalg.norm(v - d * t[:, :, None], axis=-1), axis=1)


def landings():
    # The tracked point is near the end of the fastener. The direction
    # to the contact face comes from its projected parallax across the bow.
    # Solve the distance constraint along the bearing to the washer.
    span = 0.0058
    back = mount.copy()
    back[:, :2] += [[5, -6.5], [-0.5, 5.5], [-1, 5.5], [-4, 6]]
    tip = world(mount)
    d = world(back)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    along = sheet.dot(d, tip)
    lateral = tip - d * along[:, None]
    h = np.sqrt(span**2 - sheet.dot(lateral, lateral))
    normal = (lateral - d * h[:, None]) / span
    centre = tip - normal * span
    right = np.cross(normal, [0, 1, 0])
    right /= np.linalg.norm(right, axis=1, keepdims=True)
    up = np.cross(normal, right)
    phi = np.arange(12) * (2 * np.pi / 12)
    rim = centre[:, None, :] + 0.00475 * (
        np.cos(phi)[None, :, None] * right[:, None, :] + np.sin(phi)[None, :, None] * up[:, None, :]
    )
    return np.vstack((centre, rim.reshape(-1, 3)))


def shell(cache, step):
    low, top, loop = outline(cache)
    fixed = np.vstack((loop, landings()))
    uv, d, t = sheet.fit(project(fixed), fixed[:, 2], len(loop), step)
    X = world(np.column_stack((uv, d)))
    X[: len(fixed)] = fixed
    track = (
        np.fromfile(cache / "kerrville.track", dtype="<f4").astype(float).reshape(-1, 16)[:, 6:12]
    )
    r = Rotation.from_rotvec(track[:, :3]).as_matrix()
    eyes = -np.einsum("nik,ni->nk", r, track[:, 3:])
    n, margin = sheet.frames(X, t, eyes)
    print(
        f"{len(loop)} boundary edges, {len(X)} vertices, {len(t)} triangles, {margin:.3f} m minimum signed eye distance"
    )
    # A vertex on the seat plus its 12 neighbouring samples must form
    # a flat disk. Check the actual triangles, including changes in step.
    for i, tip in enumerate(world(mount)):
        j = len(loop) + i
        start = len(loop) + len(mount) + 12 * i
        ids = np.unique(t[(t == j).any(axis=1)])
        if (
            not np.array_equal(ids, np.r_[j, start : start + 12])
            or np.linalg.norm(X[j] + n[j] * 0.0058 - tip) > 1e-8
        ):
            raise ValueError("Seat is split or fastener off axis")
    direct = nearest(X, low)
    rest = nearest(X, loop[len(low) :])
    if len(X) > 65535 or np.min(direct + rest) < 1e-5:
        raise ValueError("Check seam intervals and vertex count")
    return (
        np.column_stack((physical(X), physical(n), nearest(X, top), direct / (direct + rest))),
        t,
        len(loop),
        top,
    )


def emit(cache, step):
    v, t, first, top = shell(cache, step)
    # First 16 bytes give format revision, vertex count, face count and
    # index of the four seats. Keep full precision at both shared seams.
    raw = (
        struct.pack("<4sIII", b"EFR1", len(v), len(t), first)
        + v.astype("<f4").tobytes()
        + t.astype("<u2").tobytes()
    )
    dest = cache / "kerrville.shell.zst"
    subprocess.run(
        ["zstd", "-q", "-14", f"--stream-size={len(raw)}", "-f", "--check", "-o", str(dest)],
        input=raw,
        check=True,
    )
    print(f"{len(raw):,} bytes raw, {dest.stat().st_size:,} bytes installed")
    with (cache / "traveler_pad.inc").open("w") as f:
        f.write("// Shared boundary with the fitted header. See research/traveler/header.py.\n")
        f.write("constexpr V3 pad[]{\n")
        for x, y, z in physical(top[::9]):
            f.write(f"    {{{x:.9f}, {y:.9f}, {z:.9f}}},\n")
        f.write("};\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rig", type=Path)
    parser.add_argument("--sections", type=Path, help="Stage the assembled cabin sections")
    parser.add_argument("--track", type=Path, default=Path("assets/kerrville.track"))
    args = parser.parse_args()
    if args.sections:
        import screen

        args.rig.mkdir(exist_ok=True, parents=True)
        shapes = {}
        for key in ("side", "trim", "seal", "flange"):
            cabin = screen.section(key, args.sections)
            shapes[key] = cabin[:, [0, 2, 1]] * [1, -1, 1]
        np.savez(args.rig / "profiles.npz", **shapes)
        dest = args.rig / "kerrville.track"
        if dest.resolve() != args.track.resolve():
            shutil.copyfile(args.track, dest)
    emit(args.rig, 34)
