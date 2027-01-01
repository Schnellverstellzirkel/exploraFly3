"""Pack one 24-bit terrain stencil per supported host cell, in 40 m pages."""

import argparse
import subprocess
from pathlib import Path

import bands
import numpy as np
from dictionary import metric
from scipy.spatial import cKDTree


def bounds(base, group):
    # Return legal integer deltas in units of 1/128 m. Interpolation of
    # 1/16 m anchors at quarter phases can produce half of one residual unit.
    p = bands.POSITIONS[group]
    coef = np.array(
        [[(4 - u) * (4 - v), u * (4 - v), (4 - u) * v, u * v] for u, v in p], dtype=np.int32
    )
    b = base.astype(np.int32)
    origin = b @ coef.T
    support = b[:, np.any(coef, axis=0)]
    lo = support.min(axis=1)[:, None] * 8 - origin // 2
    hi = support.max(axis=1)[:, None] * 8 - (origin + 1) // 2
    return lo, hi


class Quantizer:
    def __init__(self, table):
        self.table = table
        self.scale = metric(table.shape[1] // 3)
        self.tree = cKDTree(table[1:] @ self.scale)

    def assign(self, records, group):
        target = records["target"][:, group]
        lo, hi = bounds(records["base"], group)
        if ((target < lo) | (target > hi)).any():
            raise ValueError("Reference escaped height bounds")
        key = target @ self.scale
        result = np.ones(len(records), np.uint16)
        pending = np.arange(len(result))
        # Under hard bounds a more distant feasible code is preferable to
        # clipping on every GPU height read. All-zero residual always fits.
        for count in (1, 5, 20, 60):
            if not len(pending):
                break
            _, indices = self.tree.query(key[pending], k=count)
            ids = (indices + 1).reshape(len(pending), count)
            candidate = self.table[ids]
            fits = ((candidate >= lo[pending, None, :]) & (candidate <= hi[pending, None, :])).all(
                axis=-1
            )
            use = fits.any(axis=1)
            result[pending[use]] = ids[use, np.argmax(fits[use], axis=1)]
            pending = pending[~use]
        return result


def pack(edge, interior, codes):
    # A true zero is missing. Code one describes zero residual and full support.
    book = []
    for group in edge, interior:
        host = np.zeros((len(group), 1), np.int16)
        t = (np.hstack([host, group]).astype("<u2") << 4) | 15
        t[0] = 0
        book.append(t.ravel())
    book = np.concatenate(book).astype("<u2")
    cells = codes.reshape(1024, 4, 1024, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    active = np.flatnonzero(cells.any(axis=1))
    records = np.empty((len(active), 13), dtype="<u4")
    records[:, 0] = active
    source = cells[active]
    records[:, 1:9] = source.astype("<u2").view("<u4")
    records[:, 9:13] = (source >> 16).astype("u1").view("<u4")
    return b"EFB1" + book.tobytes() + records.tobytes()


def encode(region, path, output):
    table = np.load(path / "book.npz")
    edge = Quantizer(table["edge"])
    interior = Quantizer(table["interior"])
    data = np.memmap(path / (region + ".samples"), bands.DTYPE, "r")
    codes = np.zeros(bands.SIDE**2, dtype=np.uint32)
    step = 65536
    for start in range(0, len(data), step):
        batch = data[start : start + step]
        s = edge.assign(batch, slice(0, 3))
        w = edge.assign(batch, slice(3, 6))
        i = interior.assign(batch, slice(6, 15))
        codes[batch["key"]] = (
            s.astype(np.uint32) | (w.astype(np.uint32) << 6) | (i.astype(np.uint32) << 12)
        )
        if start % (16 * step) == 0:
            print(region, start, "of", len(data), flush=True)
    payload = pack(edge.table, interior.table, codes)
    target = output / (region + ".bands.zst")
    packed = subprocess.check_output(
        ["zstd", "-q", "-T1", "-12", f"--stream-size={len(payload)}", "-c"], input=payload
    )
    target.write_bytes(packed)
    print(target, len(payload), len(packed), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--path", type=Path, default=bands.CACHE)
    parser.add_argument("--out", type=Path, default=bands.CACHE)
    parser.add_argument("--region", choices=bands.outcrop.sites)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    for region in [args.region] if args.region else ("fjord", "olden"):
        encode(region, args.path, args.out)
