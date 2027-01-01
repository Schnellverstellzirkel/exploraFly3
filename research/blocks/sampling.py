"""Check the dry facet filter and contact ramp on the measured heath stream."""

import subprocess
import sys
from pathlib import Path

import cv2
import numpy as np

from profile import camera, exposed, library, support, unit

ROOT, BASIS, DIAMETER = support()
cv2.setNumThreads(1)


def relief():
    """Fit the material's tangent slopes to the stored cleavage heights."""
    raw = subprocess.check_output(["zstd", "-qdc", "assets/strata.mat.zst"])
    atlas = np.frombuffer(raw, "u1", 1024 * 1024 * 4).reshape(1024, 1024, 4) / 255.
    pitch = 6 / 1.9 / 1024
    z = (atlas[:, :, 3] - .5) * pitch / .0205
    gradient = np.stack([(np.roll(z, 1, i) - np.roll(z, -1, i)) / (2 * pitch)
                         for i in [1, 0]], axis=2)
    slope = .58 * (2 * atlas[:, :, :2] - 1)
    gain = (gradient * slope).sum() / (gradient ** 2).sum()
    return ((z - z.mean()) * gain).ravel()


def raster(triangles, faces, view, eye, focal):
    # Tangent-clipped proxy for the rendered boundary of each visible face.
    mask = np.zeros((700, 1120), np.uint8)
    for tri in triangles:
        p = exposed(tri)
        if len(p) < 3:
            continue
        q = (p - eye) @ view.T
        xy = ((q[:, :2] / q[:, 2, None]) * focal + [560, 350]).astype(np.float32)
        if cv2.contourArea(xy, oriented=True) < 0:
            n = np.cross(tri[1] - tri[0], tri[2] - tri[0])
            label = np.argmax(faces[:, :3] @ n) + 1
            cv2.fillConvexPoly(mask, np.int32(xy), int(label))
    return mask


def footprint(face, x, y, eye, view, focal):
    # Finite differences of the camera ray's intersection with the facet.
    pixel = np.array([[0, 0], [1, 0], [0, 1]]) + [x + .5 - 560, y + .5 - 350]
    ray = np.column_stack([pixel, np.full(3, focal)]) @ view
    point = ray * ((face[3] - eye @ face[:3]) / (ray @ face[:3]))[:, None]
    return np.linalg.svd(point[1:] - point[0], compute_uv=False) * DIAMETER * 1000


def compare(name, mask, folders, faces, eye, view, focal):
    def read(folder):
        image = cv2.imread(str(Path(folder, name + ".png")), cv2.IMREAD_GRAYSCALE)
        if image is None:
            raise ValueError(f"Missing {name}.png in {folder}")
        return cv2.resize(image.astype(np.float32), (1120, 700), interpolation=cv2.INTER_AREA)

    images = [read(f) for f in folders]
    for k in range(14):
        keep = cv2.erode((mask == k + 1).astype("u1"), np.ones((9, 9), "u1")) > 0
        if keep.sum() < 1000:
            continue
        y, x = np.where(mask == k + 1)
        axes = footprint(faces[k], x.mean(), y.mean(), eye, view, focal)
        row = []
        for image in images:
            grad = np.stack([cv2.Sobel(image, -1, i, 1 - i)[keep] for i in range(2)])
            lo, hi = np.linalg.eigvalsh(np.cov(grad))
            row.extend([np.sqrt(((image - images[0])[keep] ** 2).mean()), np.sqrt(hi / lo)])
        print(name, "face", k, "pixels", keep.sum(), "mm", axes.round(1),
              "RMS and gradient ratio", np.round(row, 3))


def interval(p, direction, faces):
    # Positive sun ray against all supporting half spaces.
    normal = faces[:, :3].T
    cosine = direction @ normal
    t = (faces[:, 3] - p @ normal) / np.maximum(1e-5, np.abs(cosine))
    a = np.where(cosine < 0, -t, 0.).max(axis=1)
    b = np.where(cosine >= 0, t, 1.98).min(axis=1)
    return a, b - a


def ramp(t):
    x = np.clip(.5 + .5 * t, 0., 1.)
    return x * x * (3 - 2 * x)


def coverage(mask, faces, eye, view, focal, sun, heights, count=512):
    # Fix the receiver to the origin's tangent to isolate the footprint.
    y, x = np.nonzero(cv2.dilate(mask, np.ones((5, 5), "u1"), iterations=85) * (mask == 0))

    def receiver(x, y):
        ray = np.stack([x + .5 - 560, y + .5 - 350, np.full(len(x), focal)], axis=1) @ view
        scale = -eye[2] / ray[:, 2]
        return eye + ray * scale[:, None], scale, ray

    p, pixel, _ = receiver(x, y)
    lo, gap = interval(p, sun, faces)
    # Symmetric, fixed band about each possible transition. The mask
    # excludes the block's own surface, independently of the shadow.
    near = (pixel > 0) & (lo > 0) & (lo < 1.6) & (np.abs(gap) < 10 * pixel)
    x, y, lo, gap, pixel = [z[near] for z in [x, y, lo, gap, pixel]]

    def delta(xx, yy):
        q, _, _ = receiver(xx, yy)
        return (interval(q, sun, faces)[1] - gap) * (xx - x + yy - y)

    change = np.stack([delta(x ^ 1, y), delta(x, y ^ 1)], axis=1)
    change *= np.minimum(1., 24 * pixel / np.maximum(1e-7, np.linalg.norm(change, axis=1)))[:, None]
    screen = np.stack([x + .5 - 560, y + .5 - 350], axis=1) / focal
    gradient = np.column_stack([change, -(change * screen).sum(axis=1)]) @ view
    normal = (gradient @ sun) / max(.18, sun[2])
    gradient[:, 2] -= normal
    height = np.minimum(.0052 / DIAMETER, .16 * lo)
    variance = (change ** 2).sum(axis=1) / 12
    variance += ((gradient ** 2).sum(axis=1) * ((.00465 * lo / 2) ** 2 + height ** 2)
                 + (normal * height) ** 2) / pixel ** 2
    old = ramp(gap / (.0093 * lo + 1.5 * pixel))
    new = ramp(gap / np.sqrt(np.maximum(.05 * pixel ** 2, 5 * variance)))
    # Independent visibility, varying the point inside the pixel, the
    # direction across the solar disc and unresolved height on both surfaces.
    rng = np.random.default_rng(283)
    u = unit(np.cross(sun, [1., 0., 0.]))
    v = np.cross(sun, u)
    reference = np.zeros(len(x))
    for i, (dx, dy, radius) in enumerate(rng.random((count, 3))):
        angle = i * 2.39996323
        direction = sun + .00465 * np.sqrt(radius) * (np.cos(angle) * u + np.sin(angle) * v)
        p, _, ray = receiver(x + dx - .5, y + dy - .5)
        h = rng.choice(heights, (len(x), 3)) / DIAMETER
        h *= np.minimum(1., .16 * lo * DIAMETER / .0052)[:, None]
        p += ray * (h[:, 0] / ray[:, 2])[:, None] + h[:, 1, None] * u + h[:, 2, None] * v
        reference += interval(p, direction, faces)[1] >= 0.
    error = np.stack([old, new]) - reference / count
    return len(x), np.sqrt((error ** 2).mean(axis=1)).round(4)


if __name__ == "__main__":
    if len(sys.argv) != 5:
        raise SystemExit("sampling.py mesh.bin supersampled before after")
    vertices, planes, indices = library(sys.argv[1])
    heights = relief()
    print("relief RMS in mm", heights.std() * 1000)
    for line in Path(__file__).with_name("vision.txt").read_text().splitlines():
        name, *values = line.split()
        if name == "talus":
            continue
        x, y, z, az, el, saz, sel, fov, _ = map(float, values)
        eye = (np.array([x, y, z]) - ROOT) @ BASIS.T / DIAMETER
        view, sun = camera(az, el) @ BASIS.T, camera(saz, sel)[2] @ BASIS.T
        focal = 350 / np.tan(np.radians(fov / 2))
        mask = raster(vertices[39, indices], planes[39], view, eye, focal)
        if name in ("s6", "side", "end", "close", "macro"):
            compare(name, mask, sys.argv[2:], planes[39], eye, view, focal)
        if name in ("close", "macro"):
            continue
        n, rms = coverage(mask, planes[39], eye, view, focal, sun, heights)
        print(name, "shadow samples", n, "coverage RMS", rms)
