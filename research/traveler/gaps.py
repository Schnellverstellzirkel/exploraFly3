"""Attribute paired F4 error to measured regions and spatial scales. Runs offline."""

import argparse
from pathlib import Path

import compare
import cv2 as cv
import numpy as np

PARTS = [
    "sky",
    "skyline",
    "land",
    "runway",
    "blade",
    "sweep",
    "seal",
    "padding",
    "liner",
    "cowl",
    "felt",
    "compass",
    "receiver",
    "panel",
    "latch",
    "lip",
    "fastener",
    "cowl-joint",
    "reveal",
    "side-pane",
]
LABELS = PARTS + [name + "-edge" for name in PARTS]
N = len(LABELS)
LUMA = np.array([[0.0722, 0.7152, 0.2126]], np.float32)
GREY = np.full((1, 3), 1 / 3, np.float32)
SIZE = (480, 270)
BLOCKS = (80, 45)
X, Y = np.meshgrid(np.arange(SIZE[0]), np.arange(SIZE[1]))
TILE = (Y // 6) * BLOCKS[0] + X // 6
FOLD = ((X + Y) % 2).astype("f")


def reduce4(x):
    return cv.resize(x, SIZE, interpolation=cv.INTER_AREA)


def reduce24(x):
    return cv.resize(x, BLOCKS, interpolation=cv.INTER_AREA)


def directional(ref, game, visible):
    # Local Taylor test on a checkerboard split. Estimate two translation
    # coefficients from half of each tile. Score the other half. Remove
    # the mean of each half first so static light offsets receive no credit.
    # Reject the full derivative footprint if a title touches it.
    visible = cv.erode(visible, np.ones((3, 3), "u1"))
    average = (ref + game) * 0.5
    gx = cv.Sobel(average, cv.CV_32F, 1, 0, scale=1 / 32)
    gy = cv.Sobel(average, cv.CV_32F, 0, 1, scale=1 / 32)
    residual = game - ref

    def moments(w):
        count = np.maximum(1 / 36, reduce24(w))

        def mean(v):
            return reduce24(w * v) / count

        x, y, d = mean(gx), mean(gy), mean(residual)
        return (
            mean(gx * gx) - x * x,
            mean(gx * gy) - x * y,
            mean(gy * gy) - y * y,
            mean(gx * residual) - x * d,
            mean(gy * residual) - y * d,
            x,
            y,
            d,
        )

    def test(train, check):
        a, b, c, u, v, _, _, _ = train
        # A gentle ridge stabilizes straight edges. Clip displacement
        # to one 4-pixel cell, since a gradient only models small shifts.
        a, c = a + 0.125, c + 0.125
        det = a * c - b * b
        dx, dy = (u * c - v * b) / det, (v * a - u * b) / det
        scale = np.maximum(1.0, np.hypot(dx, dy) / 4.0)
        _, _, _, _, _, x, y, d = check

        def expand(z):
            return cv.resize(z, SIZE, interpolation=cv.INTER_NEAREST)

        pred = (gx - expand(x)) * expand(dx / scale) + (gy - expand(y)) * expand(
            dy / scale
        )
        return pred * (2 * (residual - expand(d)) - pred)

    a, b = moments(visible * FOLD), moments(visible * (1.0 - FOLD))
    return visible * np.where(FOLD > 0.0, test(b, a), test(a, b))


def frame_stats(ref, game, labels, mask, previous):
    # Support boundaries lie on multiples of eight, so all sixteen
    # native pixels in a cell have the same valid bit.
    valid = (mask > 0).astype("f")
    ids = labels.ravel()
    fields = {}

    def add(name, value):
        fields[name] = np.bincount(ids, weights=(valid * value).ravel(), minlength=N)

    add("area", 1.0)
    err = cv.subtract(game, ref, dtype=cv.CV_32F)
    small = reduce4(err)
    add("mae", cv.transform(reduce4(np.abs(err)), GREY))
    add("mse", cv.transform(reduce4(err * err), GREY))
    add("achromatic", reduce4(cv.transform(err, GREY) ** 2))
    add("mse4", cv.transform(small * small, GREY))
    # Nested cell means give an additive energy decomposition. A mixed
    # tile has one 24-pixel mean for each material, including boundaries.
    index = (TILE * N + labels).ravel()
    total = np.prod(BLOCKS) * N

    def pool(v):
        return np.bincount(index, weights=(valid * v).ravel(), minlength=total)

    count = pool(1.0)
    energy = np.zeros_like(count)
    for channel, plane in zip("bgr", cv.split(small), strict=True):
        add(channel, plane)
        energy += pool(plane) ** 2
    fields["mse24"] = (energy / np.maximum(1.0, 3 * count)).reshape(-1, N).sum(0)

    raw = cv.transform(ref.astype("f"), LUMA)
    diff = cv.transform(err, LUMA)
    a, d = reduce4(raw), reduce4(diff)
    b = a + d
    add("ref", a)
    add("bias", d)
    add("ymse", reduce4(diff * diff))
    add("ref4", reduce4(raw * raw) - a * a)
    add("game4", reduce4((raw + diff) ** 2) - b * b)
    add("shift", directional(a, b, valid))
    if previous is None:
        for name in (
            "pairs",
            "temporal",
            "change",
            "sweep-pair",
            "ref-motion",
            "game-motion",
        ):
            add(name, 0.0)
    else:
        last, delta, old, prior = previous
        both = old > 0
        e = diff - delta
        move = raw - last
        discrepancy = reduce4(np.abs(e))
        add("pairs", both)
        add("temporal", discrepancy * both)
        add("change", discrepancy * both * (prior != labels))
        # A visible streak can pass out of the label in one frame.
        # Count its union across both endpoints as an overlapping test.
        blade = (prior == 4) | (prior == 5) | (labels == 4) | (labels == 5)
        add("sweep-pair", discrepancy * both * blade)
        add("ref-motion", reduce4(np.abs(move)) * both)
        add("game-motion", reduce4(np.abs(move + e)) * both)

    # Coarse moments support further tests on nearly pure surfaces,
    # including field angle and common exposure across materials.
    weights = count.reshape(*BLOCKS[::-1], N)
    cells = np.stack(
        (
            weights.argmax(-1),
            weights.max(-1),
            reduce24(a),
            reduce24(b),
            *cv.split(reduce24(small)),
            reduce24(a * a) - reduce24(a) ** 2,
            reduce24(b * b) - reduce24(b) ** 2,
        ),
        axis=-1,
    ).astype("f2")
    return fields, cells, (raw, diff, mask, labels)


def measure(args):
    shape = (compare.FRAMES, *SIZE[::-1])
    if args.classes.stat().st_size != np.prod(shape):
        raise ValueError(f"{args.classes} must have shape {shape}")
    groups = np.memmap(args.classes, "u1", "r", shape=shape)
    if groups.max() >= N:
        raise ValueError("Invalid surface label")
    masks = [compare.support(k)[::4, ::4] for k in (135, 0)]
    previous = None
    region = []
    tiles = []
    for i, (ref, game) in enumerate(
        zip(compare.film(args.reference, 118), compare.film(args.game, 0), strict=True)
    ):
        table, patches, previous = frame_stats(
            ref, game, groups[i], masks[i < 135], previous
        )
        region.append(table)
        tiles.append(patches)
        if (i + 1) % 150 == 0:
            print("Measured", i + 1, "frames", flush=True)
    stats = {name: np.stack([item[name] for item in region]) for name in region[0]}
    np.savez(args.output, **stats, tiles=np.stack(tiles), labels=np.asarray(LABELS))


if __name__ == "__main__":
    cv.setNumThreads(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("classes", type=Path)
    parser.add_argument("output", type=Path)
    measure(parser.parse_args())
