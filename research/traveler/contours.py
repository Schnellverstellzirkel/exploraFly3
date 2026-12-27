"""Subpixel camera measurements from the luma of the original flight."""

import cv2 as cv
import numpy as np


def quadratic(a, b, c):
    return np.clip(0.5 * (c - a) / np.maximum(0.0001, 2 * b - a - c), -0.5, 0.5)


def corner(frames, reference, projection, bearing, half, margin=29):
    """Match a clip under a local affine warp, including near the upper crop.

    projection gives the predicted image coordinates of the corner and two
    unit steps in the reference image. The target patch is resampled into
    that frame before computing normalized correlation.
    """
    dx, dy = half
    yy, xx = np.mgrid[-dy : dy + 1.0, -dx : dx + 1.0]
    grid = np.stack((xx, yy), axis=2)
    ref = cv.remap(frames[reference], (grid + bearing - 0.5).astype("f"), None, cv.INTER_LINEAR)
    yy, xx = np.mgrid[-dy - margin : dy + margin + 1.0, -dx - margin : dx + margin + 1.0]
    grid = np.stack((xx, yy), axis=2)
    result = np.full((len(frames), 2), np.nan)
    for k, (frame, patch) in enumerate(zip(frames, projection, strict=True)):
        x, y = patch[0]
        if (
            x < -margin
            or y < -margin
            or x >= frame.shape[1] + margin
            or y >= frame.shape[0] + margin
        ):
            continue
        affine = patch[1:] - patch[0]
        pos = grid @ affine + [x - 0.5, y - 0.5]
        roi = cv.remap(
            frame, pos.astype("f"), None, cv.INTER_LINEAR, borderMode=cv.BORDER_REPLICATE
        )
        ncc = cv.matchTemplate(roi, ref, cv.TM_CCOEFF_NORMED)
        _, score, _, (x1, y1) = cv.minMaxLoc(ncc)
        if score <= 0.755 or min(x1, y1, 2 * margin - x1, 2 * margin - y1) < 1:
            continue
        sx = quadratic(ncc[y1, x1 - 1], score, ncc[y1, x1 + 1])
        sy = quadratic(ncc[y1 - 1, x1], score, ncc[y1 + 1, x1])
        p = patch[0] + (np.array([x1 + sx, y1 + sy]) - margin) @ affine
        if dx <= p[0] < frame.shape[1] - dx and dy <= p[1] < frame.shape[0] - dy:
            result[k] = p
    return result


def unmasked(k, pos):
    x, y = pos[..., 0], pos[..., 1]
    valid = (x > 6) & (x < 1914) & (y > 9) & (y < 1070)
    # Reserve the three publisher graphics, even while they fade in/out.
    return valid & ~(
        ((x < 580) & (y < 132)) | ((x > 1450) & (y > 970)) | ((x < 805) & (y > 850) & (k < 510))
    )


def peak(response, first):
    i, j = np.indices(response.shape[:2])
    s = 1 + np.argmax(response[:, :, 1:-1], axis=2)
    b = response[i, j, s]
    return s + first + quadratic(response[i, j, s - 1], b, response[i, j, s + 1]), b


def scan(frames, points, normals, offsets):
    position = points[..., None, :] + offsets[None, None, :, None] * normals[..., None, :] - 0.5
    lines = [
        cv.remap(frame, pos, None, cv.INTER_LINEAR, borderMode=cv.BORDER_REPLICATE)
        for frame, pos in zip(frames, position.astype("f"), strict=True)
    ]
    return np.stack(lines).astype("f"), position


def single(frames, k, q, n, sign, radius):
    offsets = np.arange(-radius - 3, radius + 4, dtype=np.float32)
    f, _ = scan(frames, q, n, offsets)
    grad = sign * (
        (f[:, :, 6:] - f[:, :, :-6]) * 0.25
        + (f[:, :, 5:-1] - f[:, :, 1:-5]) * 0.48
        + (f[:, :, 4:-2] - f[:, :, 2:-4]) * 0.27
    )
    response = grad * np.exp(-0.53 * (offsets[3:-3] / radius) ** 2)
    # On a pale engine cover the pavement and propeller make competing
    # edges with much less light on the bright side.
    if radius > 13:
        white = f[:, :, 6:] if sign > 0 else f[:, :, :-6]
        response *= np.clip((white - 143) / 38.0, 0.05, 1.0)
    d, b = peak(response, -radius)
    target = q + n * d[..., None]
    ok = (b > (14 if radius > 13 else 25)) & unmasked(k[:, None], target)
    return [(target, np.where(ok, b, 0))]


def double(frames, k, q, n, station):
    # A seal, a bright strip and the liner. Search the glass side first,
    # then measure the second transition relative to the first. Allow much
    # more travel where the near end was outside the reference view.
    offsets = np.arange(-40, 187, dtype=np.float32)
    f, pos = scan(frames, q, n, offsets)
    left, right = f[:, :, :-8], f[:, :, 8:]
    grad = (
        (left - right) * 0.36
        + (f[:, :, 2:-6] - f[:, :, 6:-2]) * 0.38
        + (f[:, :, 3:-5] - f[:, :, 5:-3]) * 0.26
    )
    spread = 13.0 + np.clip((5 - station) * 41.0, 0.0, 160.0)
    response = grad * np.clip((left - 95) / 55, 0.0, 1.0) * np.clip((146 - right) / 53.0, 0.0, 1.0)
    response = response * np.exp(-0.4 * (offsets[None, None, 4:-4] / spread[None, :, None]) ** 2)
    good = unmasked(k[:, None, None], pos[:, :, 4:-4])
    d, b = peak(np.where(good, response, 0), -36)
    lip = q + n * d[..., None]
    offsets = np.arange(82, dtype=np.float32)
    f, _ = scan(frames, lip, n, offsets)
    grad = (f[:, :, :-10] - f[:, :, 10:]) * 0.62 + (f[:, :, 2:-8] - f[:, :, 8:-2]) * 0.38
    width = np.interp(station, [0, 3, 5, 7, 8, 9, 10, 12], [56, 54, 51, 43, 27, 17, 14, 13])
    response = grad * np.exp(
        -0.4 * ((offsets[None, None, 5:-5] / width[None, :, None] - 1) / 0.38) ** 2
    )
    span, score = peak(response, 5)
    liner = lip + n * span[..., None]
    ok = (b > 11.0) & (score > 9) & unmasked(k[:, None], liner)
    return [(lip, np.where(b > 11.0, b, 0)), (liner, np.where(ok, score, 0))]


def edges(frames, projection, detector, *parameters):
    normal = np.gradient(projection, axis=1)[:, :, ::-1] * [-1.0, 1.0]
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    # Bound peak memory independently of the duration of the recording.
    results = []
    for start in range(0, len(frames), 20):
        sl = slice(start, min(len(frames), start + 20))
        k = np.arange(sl.start, sl.stop)
        results.append(detector(frames[sl], k, projection[sl], normal[sl], *parameters))
    for group in zip(*results, strict=True):
        targets, masses = zip(*group, strict=True)
        yield normal, np.concatenate(targets), np.concatenate(masses)
