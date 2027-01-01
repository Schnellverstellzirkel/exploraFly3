#!/usr/bin/env python3
"""Check filtered page continuity and optional 1920x1080 route-7 renders."""
from pathlib import Path
import struct
import subprocess
import sys
import numpy as np


def audit(path):
    raw = subprocess.check_output(['zstd', '-qd', '-c', path])
    tag, width, height = struct.unpack_from('<4sHH', raw)
    assert (tag, width, height) == (b'EFM1', 1120, 1200)
    offset = 8
    atlas = []
    for level in range(4):
        size = (height >> level, width >> level, 4)
        pixels = np.frombuffer(raw, 'u1', count=np.prod(size), offset=offset).reshape(size)
        if level:
            mean = atlas[-1].reshape(size[0], 2, size[1], 2, 4).mean(axis=(1, 3))
            assert np.max(np.abs(mean - pixels)) <= 1.
        # The last lidar row filters against the top of this block.
        assert not pixels[0].any()
        atlas.append(pixels)
        offset += pixels.size
    assert offset == len(raw)

    directory = atlas[0][:256, :256, :2].astype(int) - 1
    occupied = directory[:, :, 0] >= 0
    assert np.array_equal(occupied, directory[:, :, 1] >= 0)
    n = np.count_nonzero(occupied)
    assert np.unique(directory[occupied], axis=0).shape[0] == n == 1289

    def page(i, j, level):
        col, row = directory[j, i]
        if col < 0:
            return None
        y, x = (256 + row * 20) >> level, (col * 40) >> level
        r = 20 >> level
        return atlas[level][y:y + r, x:x + 2 * r].reshape(r, 2, r, 4)

    # Every active neighbour overlaps on both the albedo and carrier
    # tiles. At a missing page the entire albedo filter support is empty.
    joins = 0
    for level in (0, 1):
        mass = np.zeros(4)
        for j, i in zip(*np.where(occupied)):
            tile = page(i, j, level)
            d = 2 >> level
            core = tile[d:-d, 0, d:-d].astype(int)
            assert np.all(core[:, :, :3] <= core[:, :, 3:])
            mass += core.sum(axis=(0, 1))
            for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                other = page(i + dx, j + dy, level) if (
                    0 <= i + dx < 256 and 0 <= j + dy < 256) else None
                axis = 0 if dy else 2
                edge = np.take(tile, range(-2*d, 0) if dx + dy > 0 else range(2*d), axis=axis)
                if other is None:
                    assert not edge[:, 0].any()
                elif dx + dy > 0:
                    assert np.array_equal(edge, np.take(other, range(2*d), axis=axis))
                    joins += 1
        print(f'{10 << level} m, packed support {mass[3] * (10 << level)**2 / 255:.1f} m², '
              f'mean RGB {mass[:3] * .2 / mass[3]}')
    print(n, 'pages,', joins, 'matched joins across both scales')

    quarry_pages(atlas)


def quarry_pages(atlas):
    # B selects 20x20 reflectance pages, plus 72x72 relief and route pages
    # directly below. Inspect all levels the shader can reach.
    directory = atlas[0][:256, :256, 2].astype(int) - 1
    occupied = directory >= 0
    assert np.array_equal(np.sort(directory[occupied]), np.arange(29))
    joins = 0

    def page(i, j, level, fine):
        if not (0 <= i < 256 and 0 <= j < 256) or directory[j, i] < 0:
            return None
        index = directory[j, i]
        if fine:
            row, col = divmod(index, 12)
            y, x, r = 40 + 72 * row, 256 + 72 * col, 72
        else:
            y, x, r = 8, 256 + 20 * index, 20
        return atlas[level][y >> level:(y+r) >> level, x >> level:(x+r) >> level]

    for fine in (False, True):
        for level in range(3 if fine else 2):
            d = (4 if fine else 2) >> level
            mass = np.zeros(4)
            for j, i in zip(*np.where(occupied)):
                tile = page(i, j, level, fine)
                core = tile[d:-d, d:-d].astype(int)
                if not fine:
                    assert np.all(core[:, :, :3] <= core[:, :, 3:])
                    mass += core.sum(axis=(0, 1))
                for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                    other = page(i + dx, j + dy, level, fine)
                    axis = 0 if dy else 1
                    span = range(-2*d, 0) if dx + dy > 0 else range(2*d)
                    edge = np.take(tile, span, axis=axis)
                    if other is None:
                        # Detail is only sampled under positive reflectance coverage.
                        assert fine or not edge.any()
                    elif dx + dy > 0:
                        assert np.array_equal(edge, np.take(other, range(2*d), axis=axis))
                        joins += 1
            if not fine:
                print(f'{10 << level} m, packed support {mass[3] * (10 << level)**2 / 255:.1f} m², '
                      f'mean RGB {mass[:3] * .28 / mass[3]}')
    print(occupied.sum(), 'quarry pages,', joins, 'matched joins across both charts')


def screen(path):
    from PIL import Image
    rgb = np.asarray(Image.open(path).convert('RGB')).astype(float)
    if rgb.shape != (1080, 1920, 3):
        raise ValueError('Expected native 1920x1080')
    print(Path(path).name, end=' ')
    for area in (rgb[744:, :440], rgb[775:, 1460:]):
        pale = (area.min(axis=2) > 140) & (np.ptp(area, axis=2) < 52)
        print(f'pale {pale.mean() * 100:.2f}%, mean RGB {area.mean(axis=(0, 1)).round(1)}', end=' ')
    print()


if __name__ == '__main__':
    audit('assets/olden.plots.meadow.zst')
    for candidate in sys.argv[1:]:
        screen(candidate)
