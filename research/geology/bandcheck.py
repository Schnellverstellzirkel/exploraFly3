"""Audit a packaged stencil bank against the measured fine-grid residuals."""

import argparse
import subprocess
from pathlib import Path

import bands
import encode
import numpy as np
from dictionary import fold


def read(path, region):
    raw = subprocess.check_output(["zstd", "-qdc", path / (region + ".bands.zst")])
    if raw[:4] != b"EFB1":
        raise ValueError("Format")
    size = 64 * 4 + 4096 * 10
    book = np.frombuffer(raw, "<i2", count=size, offset=4)
    se = book[:256].reshape(-1, 4)
    ci = book[256:].reshape(-1, 10)
    pages = np.frombuffer(raw, "<u4", offset=4 + size * 2).reshape(-1, 13)
    index = pages[:, 0]
    if np.any(np.diff(index.astype(int)) <= 0):
        raise ValueError("Duplicate or unordered page")
    lo = pages[:, 1:9].view("<u2")
    hi = pages[:, 9:].view("u1")
    cells = np.zeros((1024 * 1024, 16), np.uint32)
    cells[index] = lo | (hi.astype(np.uint32) << 16)
    return (
        cells.reshape(1024, 1024, 4, 4).transpose(0, 2, 1, 3).reshape(-1),
        se[:, 1:] >> 4,
        ci[:, 1:] >> 4,
    )


def unpack(codes, edge, centre):
    return np.hstack((edge[codes & 63], edge[(codes >> 6) & 63], centre[codes >> 12]))


def report(rows, lookup):
    key, edge, centre = lookup
    if np.count_nonzero(key) != len(rows):
        raise ValueError("Missing or extra cells")
    errors = []
    for i in range(0, len(rows), 131072):
        block = rows[i : i + 131072]
        codes = key[block["key"]]
        values = unpack(codes, edge, centre)
        if not codes.all():
            raise ValueError("Missing support")
        for group in (slice(0, 3), slice(3, 6), slice(6, 15)):
            lo, hi = encode.bounds(block["base"], group)
            if np.any((values[:, group] < lo) | (values[:, group] > hi)):
                raise ValueError("Cell envelope")
        held = fold(block["key"])
        target = block["target"][held]
        errors.append(np.stack([target, values[held] - target], axis=1))
    v = np.concatenate(errors)
    print(len(rows), "complete stencils,", len(v), "held-out")
    for label, field in zip(("linear", "coded"), np.moveaxis(v, 1, 0)):
        field = field.astype("f") / 128.0
        print(
            label,
            "RMS",
            np.sqrt(np.mean(field**2)),
            "abs p50/95/99",
            np.quantile(np.abs(field), [0.5, 0.95, 0.99]),
        )
    return v


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--path", type=Path, default=bands.CACHE)
    parser.add_argument("--assets", type=Path, default=bands.CACHE)
    args = parser.parse_args()
    for region in ("fjord", "olden"):
        print(region, flush=True)
        data = np.memmap(args.path / (region + ".samples"), bands.DTYPE, "r")
        report(data, read(args.assets, region))
