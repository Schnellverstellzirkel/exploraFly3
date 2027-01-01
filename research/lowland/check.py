"""Check filtered page continuity and optional route-7 or Sandnes renders."""
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np


def audit(path):
    raw = subprocess.check_output(['zstd', '-qd', '-c', path])
    tag, width, height = struct.unpack_from('<4sHH', raw)
    assert (tag, width, height) == (b'EFM2', 1120, 1200)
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
    # Inspect the colour directory, all 4x4 work-surface directories,
    # and shared edges at every reachable mip of all four charts.
    primary = atlas[0][:256, :256, 2].astype(int) - 1
    assert np.array_equal(np.sort(primary[primary >= 0]), np.arange(29))
    detail = np.full((1024, 1024), -1)
    for j, i in zip(*np.where(primary >= 0)):
        k = primary[j, i]
        pages = atlas[0][28:32, 256 + 4 * k : 260 + 4 * k, 0].astype(int) - 1
        detail[4 * j : 4 * j + 4, 4 * i : 4 * i + 4] = pages
        alpha = atlas[0][8:28, 256 + 20 * k : 276 + 20 * k, 2]
        for y, x in np.ndindex(4, 4):
            n = pages[y, x]
            expected = alpha[2 + 4 * y : 6 + 4 * y, 2 + 4 * x : 6 + 4 * x].astype(float)
            if n < 0:
                assert not expected.any()
                continue
            a, b = divmod(n, 14)
            fine = atlas[0][9 + 18 * a : 25 + 18 * a, 1 + 18 * b : 17 + 18 * b, 3]
            # Both rows are quantized after integrating the same measure.
            assert np.max(np.abs(fine.reshape(4, 4, 4, 4).mean(axis=(1, 3)) - expected)) <= 1.0
    assert np.array_equal(np.sort(detail[detail >= 0]), np.arange(178))

    joins = 0
    for kind, directory, r, guard, levels in (
        ("colour", primary, 20, 2, 2),
        ("roads", detail, 20, 2, 2),
        ("normals", detail, 24, 1, 1),
        ("exposure", detail, 18, 1, 1),
    ):

        def page(i, j, level, directory=directory, kind=kind, r=r):
            if not (0 <= i < len(directory) and 0 <= j < len(directory)):
                return None
            k = directory[j, i]
            if k < 0:
                return None
            if kind == "colour":
                y, x = 8, 256 + 20 * k
            elif kind == "exposure":
                row, col = divmod(k, 14)
                y, x = 8 + 18 * row, 18 * col
            else:
                row, col = divmod(k, 36 if kind == "normals" else 43)
                y, x = (132 if kind == "normals" else 32) + r * row, 256 + r * col
            tile = atlas[level][y >> level : (y + r) >> level, x >> level : (x + r) >> level]
            return tile[..., 3:] if kind == "exposure" else tile

        for level in range(levels):
            d = guard >> level
            mass = np.zeros(4)
            for j, i in zip(*np.where(directory >= 0)):
                tile = page(i, j, level)
                core = tile[d:-d, d:-d].astype(int)
                if kind == "colour":
                    assert np.all(core[:, :, :3] <= core[:, :, 3:])
                    mass += core.sum(axis=(0, 1))
                if kind == "exposure":
                    mass[3] += core.sum()
                if kind == "normals":
                    used = core.max(axis=2) != 0
                    assert np.all(np.linalg.norm(core[used, :2] - 128.0, axis=1) < 128.0)
                for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                    other = page(i + dx, j + dy, level)
                    axis = 0 if dy else 1
                    span = range(-2 * d, 0) if dx + dy > 0 else range(2 * d)
                    edge = np.take(tile, span, axis=axis)
                    if other is None:
                        # Detail is only sampled under positive reflectance coverage.
                        assert kind not in ("colour", "exposure") or not edge.any()
                    elif dx + dy > 0:
                        assert np.array_equal(edge, np.take(other, range(2 * d), axis=axis))
                        joins += 1
            if kind == "exposure":
                print(f"2.5 m, packed support {mass[3] * 6.25 / 255:.1f} m²")
            if kind == "colour":
                print(
                    f"{10 << level} m, mineral {mass[2] * (10 << level) ** 2 / 255:.1f} m², "
                    f"disturbed {mass[3] * (10 << level) ** 2 / 255:.1f} m²"
                )
    print(
        (primary >= 0).sum(),
        "quarry pages,",
        (detail >= 0).sum(),
        "detail triples,",
        joins,
        "matched joins across all charts",
    )


def screen(path):
    from PIL import Image
    rgb = np.asarray(Image.open(path).convert('RGB')).astype(float)
    print(Path(path).name, end=' ')
    if rgb.shape == (553, 940, 3):
        for area in (rgb[125:183, 287:475], rgb[276:318, 255:438]):
            luma = area @ [.213, .715, .072]
            print(f'Y {luma.mean():.1f} ± {luma.std():.1f}, p95 {np.percentile(luma, 95):.1f}, '
                  f'over 205 {(luma > 205).mean() * 100:.2f}%', end=' ')
        print()
        return
    if rgb.shape != (1080, 1920, 3):
        raise ValueError('Expected native 1920x1080 or 940x553')
    for area in (rgb[744:, :440], rgb[775:, 1460:]):
        pale = (area.min(axis=2) > 140) & (np.ptp(area, axis=2) < 52)
        print(f'pale {pale.mean() * 100:.2f}%, mean RGB {area.mean(axis=(0, 1)).round(1)}', end=' ')
    print()


if __name__ == '__main__':
    audit('assets/olden.plots.meadow.zst')
    for candidate in sys.argv[1:]:
        screen(candidate)
