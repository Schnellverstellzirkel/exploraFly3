"""Measure registered pixels without modifying either image.

Give the scene name, a native-resolution frame and its diagnostic mask.
For comparability only include samples at least 6 pixels inside the game's
shoreline (15 for Vatnedalsvatnet, given its larger terrain error).
The input photographs stay local. Regions of interest are chosen to avoid
the original aircraft and to separate reflected ridges from open water.
"""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

areas = {
    'olden': ('1000154371.jpg', 6, (
        ('near', 511, 448, 307, 216),
        ('far', 500, 289, 233, 113),
        ('inlet', 392, 608, 98, 125),
        ('ridge', 569, 325, 108, 48),
        ('valley', 577, 374, 178, 76),
        ('centre', 604, 507, 103, 105),
        ('east', 741, 525, 80, 146),
    )),
    'vatn': ('1000154367.jpg', 15, (
        ('basin', 357, 510, 318, 252),
        ('cove', 162, 426, 275, 165),
        ('north', 100, 320, 560, 145),
        ('centre', 487, 635, 115, 115),
        ('south', 330, 774, 280, 150),
    )),
}


def statistics(values):
    mu = values.mean(axis=0)
    y = values @ np.array([.2126, .7152, .0722])
    return ' '.join(f'{v:5.1f}' for v in (*mu, y.std()))


def measure(scene, frame, mask):
    name, erosion, regions = areas[scene]
    photo = next(Path('.codex-attachments').glob('**/' + name), Path('work') / name)
    reference = np.asarray(Image.open(photo))[:, :, :3]
    render = np.asarray(Image.open(frame))[:, :, :3]
    water = np.asarray(Image.open(mask))[:, :, 2] > 127
    if reference.shape != render.shape or render.shape[:2] != water.shape:
        raise ValueError('Use native resolution and the corresponding mask')
    inside = ndimage.binary_erosion(water, iterations=erosion)
    print('Area         count | photo R G B  std Y     | engine R G B std Y     |    MAE   RMSE')
    for label, x, y, w, h in regions:
        rect = np.s_[y:y+h, x:x+w]
        valid = inside[rect]
        if not valid.any():
            continue
        a = reference[rect][valid].astype(float)
        b = render[rect][valid].astype(float)
        mae = np.abs(a-b).mean()
        rms = np.sqrt(np.square(a-b).mean())
        print(f'{label:12} {len(a):5} | {statistics(a)} | {statistics(b)} | {mae:6.2f} {rms:6.2f}')


if __name__ == '__main__':
    measure(*sys.argv[1:])
