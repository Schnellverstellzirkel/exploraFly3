"""Local native edge profiles on the moving, 1080p30 Kerrville shot.

Each film supplies its own slanted edges. The fit only defines a distance
axis for measuring the edge response. It never warps an image or contributes
to the independent whole-frame comparison in research.traveler.compare.
"""
import argparse
from pathlib import Path
import subprocess

import cv2 as cv
import numpy as np

from research.optics import chromatic, delivery
from research.traveler import compare


# Coarse regions of interest, then radiometric and edge-direction gates.
REGIONS = ("upper", "oblique", "post", "lining", "rim")
LINE = np.arange(-22, 24)
ACROSS = np.arange(-5, 6)
DISTANCE = np.arange(-8, 8.25, .5, dtype=np.float32)


def cabin(px, py, sign, lo, hi, vertical):
    dark = (lo < 95) & (hi > 145) & (sign > 0)
    return np.stack([
        dark & (px > 650) & (px < 1400) & (py < 460) & vertical,
        dark & (px > 120) & (px < 650) & (py < 560),
        dark & (px < 580) & (py >= 560) & (py < 760) & (not vertical),
        (py < 430) & (px < 1450) & (sign < 0) & (hi < 145),
        (px > 1470) & (py < 570) & (sign < 0) & (hi > 128) & (lo < 95) & (not vertical),
    ], axis=1)


def transverse(frame, mask, phase, vertical, spacing=19, classify=cabin):
    """Samples in order of increasing brightness, always in native pixels."""
    y, u, v = frame
    image = y.T if vertical else y
    first = 6 + phase % spacing
    delta = np.diff(image[first:-6:spacing].astype(np.float32), axis=1)
    strength = np.abs(delta)
    peaks = (strength >= 9) & (strength == cv.dilate(strength, np.ones((1, 21), np.uint8)))
    t, h = np.nonzero(peaks[:, 23:-23])
    h += 23
    sign = np.sign(delta[t, h]).astype(int)
    h += sign < 0
    t = first + t * spacing
    line = h[:, None] + sign[:, None] * LINE
    x, z = (t[:, None], line) if vertical else (line, t[:, None])
    lum = y[z, x]
    lo = np.median(lum[:, :8], axis=1)
    hi = np.median(lum[:, -8:], axis=1)
    good = (hi - lo > 42) & (lo < 145) & np.all(mask[z, x] > 0, axis=1)
    good &= (np.ptp(lum[:, :8], axis=1) < 22) & (np.ptp(lum[:, -8:], axis=1) < 22)
    px, py = (t, h) if vertical else (h, t)
    regions = classify(px, py, sign, lo, hi, vertical)
    good &= regions.any(axis=1)
    if not good.any():
        return None
    h, t, sign, lo, hi, x, z = (a[good] for a in (h, t, sign, lo, hi, x, z))
    regions = regions[good].argmax(axis=1)

    # Fit the 50% locations in eleven adjacent scans. This removes the
    # local slope before stacking and leaves a subpixel irregularity measure.
    window = image[t[:, None, None] + ACROSS[None, :, None],
                   h[:, None, None] + sign[:, None, None] * np.arange(-10, 12)]
    half = .5 * (lo + hi)[:, None, None]
    crossing = (window[:, :, 1:] > half) & (window[:, :, :-1] <= half)
    j = np.where(crossing, abs(np.arange(-10, 11)), 100).argmin(axis=2)
    a, b = np.arange(len(h))[:, None], np.arange(len(ACROSS))
    left = window[a, b, j]
    right = window[a, b, j + 1]
    sub = j - 10 + (half[:, :, 0] - left) / np.maximum(1, right.astype(int) - left)
    slope = sub @ ACROSS / (ACROSS @ ACROSS)
    centre = sub.mean(axis=1)
    cosine = 1. / np.hypot(1., slope)
    error = sub - ACROSS[None, :] * slope[:, None] - centre[:, None]
    spread = error.std(axis=1)
    keep = (abs(slope) <= 1) & crossing.any(axis=2).all(axis=1)
    keep &= (spread < .75) & (abs(centre - .5) < 3)
    if not keep.any():
        return None

    # Luma variation along the fitted edge including local phase, surface
    # texture, reconstruction and coding. Use original 4:2:0 samples.
    fitted = centre[:, None] + ACROSS * slope[:, None]
    col = np.clip(fitted + 10, 0, 20.999)
    k = col.astype(int)
    edge = window[a, b, k] * (1. - (col - k)) + window[a, b, k + 1] * (col - k)
    roughness = edge.std(axis=1)
    samples = np.stack([y[z, x], u[z // 2, x // 2], v[z // 2, x // 2]], axis=1)
    positions = np.c_[t, h + sign * centre, sign, slope * sign]
    stats = np.c_[spread * cosine, roughness, hi - lo]
    return (regions[keep], positions[keep], stats[keep],
            profile(samples[keep], centre[keep], cosine[keep]))


def profile(data, centre, cosine):
    data = data.astype(np.float32)
    lo = np.median(data[:, :, :8], axis=2, keepdims=True)
    hi = np.median(data[:, :, -8:], axis=2, keepdims=True)
    step = (data[:, 0] - lo[:, 0]) / (hi[:, 0] - lo[:, 0])
    # Remove the plateau colours by the corresponding luma step. The two
    # residuals are in full-range B'-Y' and R'-Y' codes, as in chromatic.py.
    data -= lo + np.clip(step[:, None], 0, 1) * (hi - lo)
    data[:, 0] = step
    data[:, 1] *= 1.8556 * 255 / 224
    data[:, 2] *= 1.5748 * 255 / 224
    at = DISTANCE / cosine[:, None] + centre[:, None] - LINE[0]
    a = np.arange(len(data))[:, None]
    j = at.astype(int)
    return (data[a, :, j] + (at - j)[:, :, None] *
            (data[a, :, j + 1] - data[a, :, j])).astype(np.float32)


def adjacent(now, before):
    """Match the same section at the nearest tangent row on the previous frame.

    The phase advances one pixel. Use a first-order slope correction. Narrow
    lines, switches of material and large moves can invalidate the match.
    """
    now_id, coords, stats, curves = now
    result = np.full((len(stats), 3), np.nan)
    if before is None:
        return result
    prev_id, previous, prior, profiles = before
    t, h, sign, slope = coords.T
    z, j, side, angle = previous.T
    a, b = np.nonzero(((t[:, None] - z) == 1) & (sign[:, None] == side) &
                      (now_id[:, None] == prev_id) & (abs(slope[:, None] - angle) < .15))
    move = abs(h[a] - j[b] - slope[a]) / np.hypot(1, slope[a])
    good = (move < 9) & (np.bincount(a[move < 9], minlength=len(stats))[a] == 1)
    a, b = a[good], b[good]
    result[a, 0] = move[good]
    result[a, 1] = abs(stats[a, 2] - prior[b, 2])
    result[a, 2] = np.mean(abs(curves[a, :, 0] - profiles[b, :, 0]), axis=1)
    return result


def subsampled(rgb):
    """Pool an RGB capture over the same centred cells as the F4 shader."""
    rgb = rgb.astype(np.float32)
    y = cv.transform(rgb, delivery.Y709)

    def subsample(delta):
        return cv.resize(delta + 128., (960, 540), interpolation=cv.INTER_AREA)

    cb = subsample((rgb[:, :, 2] - y) * (224 / 255 / 1.8556))
    cr = subsample((rgb[:, :, 0] - y) * (224 / 255 / 1.5748))
    return tuple(np.rint(q).astype(np.uint8) for q in (y * (219 / 255) + 16., cb, cr))


def frames(path, start, count):
    if path.suffix.lower() == ".png":
        bgr = cv.imread(str(path))
        if bgr is None or bgr.shape != (1080, 1920, 3):
            raise ValueError(f"{path} must be a native 1920x1080 capture")
        yield subsampled(bgr[:, :, ::-1])
        return
    if path.suffix.lower() == ".mkv":
        # A lossless RGB export isolates the effects of distribution.
        info = subprocess.check_output([
            "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
            "stream=codec_name,pix_fmt", "-of", "csv=p=0", str(path)])
        if info.strip() == b"ffv1,bgra":
            delivery.check_size(path)
            for rgb in delivery.decode(path, start, count):
                yield subsampled(rgb)
            return
    yield from chromatic.frames(path, start, count)


def gather(path, source, start, count, fit, clips=False):
    rows = []
    masks = [cv.erode(compare.support(i), np.ones((11, 11), np.uint8)) for i in [135, 0]]
    previous = [None, None]
    first = 118 + start if source else (0 if clips else start)
    for j, frame in enumerate(frames(path, first, count)):
        index = 30 * start + j
        second = 118 + index // 30
        if fit and second not in compare.FIT:
            previous = [None, None]
            continue
        for vertical in [True, False]:
            batch = transverse(frame, masks[index < 135], index, vertical, 3 if count == 1 else 19)
            if batch:
                motion = adjacent(batch, previous[vertical])
                region, _, stats, profiles = batch
                rows.append((np.full(len(region), second), region, np.c_[stats, motion], profiles))
            previous[vertical] = batch
    if not rows:
        raise ValueError(f"No suitable edge in {path}")
    return tuple(np.concatenate(fields) for fields in zip(*rows, strict=True))


def report(data, label, reference=None):
    second, region, stats, profiles = data
    result = {}
    check = np.isin(second, compare.CHECK)
    fit = np.isin(second, compare.FIT)
    print(label)
    print("sample   crop     count  W20   min    max     B-Y    R-Y    px   Ysd  errors Y B R")
    samples = [("fit", fit), ("check", check)]
    if not fit.all() and not check.all():
        samples.append(("whole", second > 0))
    for group, mask in samples:
        if not mask.any():
            continue
        errors = []
        for i, name in enumerate(REGIONS):
            selected = mask & (region == i)
            count = selected.sum()
            if count < 10:
                continue
            p = np.median(profiles[selected], axis=0)
            pos, sigma, contrast = np.median(stats[selected, :3], axis=0)
            result[group, i] = (p, contrast)
            y = p[:, 0]
            a, b = np.interp([.2, .8], np.maximum.accumulate(y), DISTANCE)
            blue, red = np.mean(p[8:25, 1:], axis=0)
            text = (f"{group:7s} {name:8s} {count:5d} {b-a:5.2f} {y[:16].min():6.3f} "
                    f"{y[16:].max():6.3f} {blue:6.2f} {red:6.2f} {pos:5.3f} {sigma:5.2f}")
            if reference and (group, i) in reference:
                target, level = reference[group, i]
                error = np.mean(np.abs(target - p), axis=0) * [level, 1., 1.]
                errors.append(error)
                text += "   " + " ".join(f"{e:5.2f}" for e in error)
            print(text)
        if errors:
            print(group, "mean profile errors", np.round(np.mean(errors, axis=0), 3))
        speed = stats[:, 3]
        for kind, choose in (("slow", speed < 1), ("moving", speed > 3)):
            valid = mask & choose
            if valid.any():
                change, shape = np.median(stats[valid, 4:6], axis=0)
                print(f"{group:7s} {kind:8s} {valid.sum():5d}  Δcontrast {change:.2f}"
                      f"  Δprofile {100*shape:.2f}%")
    return result


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("films", type=Path, nargs="*")
    parser.add_argument("--fit", action="store_true", help="restrict to six calibration seconds")
    parser.add_argument("--start", type=int, default=0, help="first game second")
    parser.add_argument("--count", type=int, default=compare.FRAMES, help="number of frames")
    parser.add_argument("--clips", action="store_true", help="game films begin at --start")
    args = parser.parse_args()
    if not 0 <= args.start * 30 < args.start * 30 + args.count <= compare.FRAMES:
        parser.error("Choose an interval inside the 930-frame approach")
    if any(film.suffix.lower() == ".png" for film in args.films) and args.count != 1:
        parser.error("Use --count 1 when comparing native PNG captures")
    settings = args.start, args.count, args.fit, args.clips
    ref = report(gather(args.reference, True, *settings), args.reference)
    for film in args.films:
        report(gather(film, False, *settings), film, ref)
