"""Count exact repetition of 10 m stand samples, including translated groups."""
import sys
import numpy as np


def stats(path):
    rows = np.fromfile(path, dtype='<u2,<u2,u1,u1')
    x, y, h, r = (rows[k].astype(int) for k in rows.dtype.names)
    keep = (x < 65440) & (y < 65440)
    x, y, h, r = x[keep], y[keep], h[keep], r[keep]
    cell = x//160 + 409*(y//160)
    count = np.bincount(cell, minlength=409*409)
    offsets = np.r_[0, count.cumsum()]
    encoded = ((h*256+r)*256*256 + 256*(x%160)+y%160).astype('<u4')
    order = np.lexsort((encoded, cell))
    ids = np.flatnonzero(count >= 3)
    print(path, len(x), 'records in', len(ids), 'groups of at least three, plus smaller groups')
    for mode in ("exact", "translated", "marks", "positions"):
        group = encoded[order]
        if mode=="translated":
            # Separate signed x and y differences without overlap.
            points = group.astype(np.int64)
            local = ((points >> 8) & 255)*512 + (points & 255)
            relative = local - local[offsets[cell[order]]]
            group = ((points >> 16) << 18) + relative
        if mode=="marks":
            group = group >> 16
        if mode=="positions":
            local = encoded & 65535
            group = local[np.lexsort((local, cell))]
        keys = [group[offsets[i]:offsets[i+1]].tobytes() for i in ids]
        unique, code = np.unique(keys, return_inverse=True)
        grid = np.zeros(409*409, int)
        grid[ids] = code+1
        grid = grid.reshape(409, 409)
        close = np.zeros_like(grid, bool)
        for iy in range(0, 6):
            for ix in range(-5, 6):
                if iy*iy+ix*ix > 25 or (iy == 0 and ix <= 0):
                    continue
                a = grid[:409-iy, max(0, -ix):min(409, 409-ix)]
                b = grid[iy:, max(0, ix):min(409, 409+ix)]
                matches = (a > 0) & (a == b)
                close[:409-iy, max(0, -ix):min(409, 409-ix)] |= matches
                close[iy:, max(0, ix):min(409, 409+ix)] |= matches
        print(mode, len(unique), 'unique,',
              100*len(unique)/len(ids), '% ·', close.sum(), 'groups repeat within 50m')


for filename in sys.argv[1:]:
    stats(filename)
