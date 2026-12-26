"""Numerical camera curve calibration. No source pixels or curves in the game."""
from pathlib import Path
from zipfile import ZipFile
from hashlib import sha256
import sys
import numpy as np

grey = .18 / .82
measured_grey = .18


def srgb(a):
    x = np.maximum(0, a)
    return np.where(x < .0031308, 12.92*x, 1.055*x**(1/2.4)-.055)


def linear(b):
    return np.where(b < .04045, b/12.92, ((b+.055)/1.055)**2.4)


def response(x, toe):
    h = x * (x + toe)
    return h / (h + (grey + toe))


def reference(path, stops):
    digest = sha256(Path(path).read_bytes()).hexdigest()
    if digest != 'd030d1ee3cd3243b412dd817b7479873f3680aaea33baaa9c127752880eacd63':
        raise ValueError(f'Unexpected database {digest}')
    with ZipFile(path) as archive:
        lines = archive.read('dorfCurves.txt').decode('latin1').splitlines()
    measured, names = [], []
    for i in range(0, len(lines), 6):
        name, kind, _, ii, _, bb = lines[i:i+6]
        if kind != 'mlab-lin-lin':
            continue
        x, y = np.fromstring(ii,sep=' '), np.fromstring(bb,sep=' ')
        if len(x) != len(y):
            raise ValueError(name)
        # Align the unknown horizontal scale on neutral grey. Use a single
        # sRGB EOTF assumption for comparing all displayed code values.
        middle = np.interp(srgb(measured_grey), y, x)
        measured.append(np.interp(middle * 2**stops, x, y))
        names.append(name)
    return np.array(measured), np.array(names)


def assess(path):
    stops = np.arange(-6., 2.001, .125)
    y, names = reference(path, stops)
    typical = np.median(y, axis=0)
    x = grey * 2**stops

    # Optimize a single nonnegative parameter with the grey anchor exact.
    candidates = np.linspace(0, .30, 3001)
    output = srgb(response(x[None, :], candidates[:, None]))
    rms = np.sqrt(np.mean((output - typical)**2, axis=1))
    mae = np.mean(np.abs(output - typical), axis=1)
    toe = candidates[np.argmin(rms)]
    slope = (1-measured_grey)*(1+grey/(grey+toe))
    print(len(names), 'channel curves, joint median over aligned codes')
    print(f'RMS fit toe {toe:.5f}, MAE fit toe {candidates[np.argmin(mae)]:.5f}, slope {slope:.6f}')
    print(f'{srgb(response(9.6*grey, toe))*255:.2f} codes at nominal saturation')

    def report(label, curve):
        error = 255 * np.abs(curve - typical)
        levels = ' '.join(f'{v:6.1f}' for v in curve[::8] * 255)
        print(f'{label:14s} {levels} {np.sqrt(np.mean(error**2)):6.2f} {np.mean(error):6.2f}')

    print('Stops         ', ' '.join(f'{v:6.0f}' for v in stops[::8]), '   RMS    MAE')
    report('Measured', typical)
    report('Old', srgb(x/(1+x)))
    report('One parameter', srgb(response(x,toe)))
    # Refit for each recording group. The archive has many measurements
    # of one camera. Report this bias before interpreting the aggregate.
    for prefix in ('dscs315', 'FP2900', 'optura', 'Sony'):
        selected = np.char.startswith(names, prefix)
        subset = np.median(y[selected], axis=0)
        scores = np.sqrt(np.mean((output-subset)**2,axis=1))
        k = np.argmin(scores)
        print(prefix, int(selected.sum()), 'toe', round(candidates[k],4),
              'fit RMS', round(255 * scores[k],2),
              'global RMS', round(255 * scores[np.argmin(rms)],2))


if __name__ == '__main__':
    assess(sys.argv[1] if len(sys.argv)>1 else '.cache/optics/dorf.zip')
