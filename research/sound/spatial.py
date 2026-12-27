"""Run a repeatable head turn and measure six nonoverlapping cruise intervals."""

import argparse
from pathlib import Path

import numpy as np
from character import METER, RATE, concentration, render
from scipy import signal


def lateral(binary):
    # Above 1.2 kHz the arriving blade edge can be localized separately
    # from the deep, nearly centred installation pressure.
    x = render(binary, "turn")
    band = signal.butter(3, 1200, fs=RATE, btype="high", output="sos")
    high = signal.sosfilt(band, x, axis=0)
    print(f"{binary.name}    pose      R-L dB    R-L frames   peak correlation")
    for name, a, b in [
        ("forward", 0.25, 0.95),
        ("right", 2.3, 2.95),
        ("left", 4.25, 4.95),
        ("aft", 6.9, 7.44),
        ("return", 8.64, 8.99),
    ]:
        left, right = high[int(a * RATE) : int(b * RATE)].T
        ll, rr = left @ left, right @ right
        lag = len(left) - 1
        response = signal.correlate(right, left, method="fft") / np.sqrt(ll * rr)
        response = response[lag - 48 : lag + 49]
        print(
            f"{name:>17} {10 * np.log10(rr / ll):+9.3f} {np.argmax(response) - 48:+11d} {response.max():15.3f}"
        )


def cruise(binary, scene):
    import mosqito.sq_metrics as sq

    # As in assess.py, compare at -27 LUFS and assign 88 dB SPL to
    # full-scale RMS as a repeatable convention for these models.
    x = render(binary, scene, "--long")[RATE:]
    level = METER.integrated_loudness(x)
    pressure = x[:, 0].reshape(6, RATE * 3) * (2e-5 * 10 ** ((88 - 27 - level) / 20))
    sharp, rough = [], []
    for window in pressure:
        loud, specific, _ = sq.loudness_zwst(window, RATE)
        sharp.append(sq.sharpness_din_from_loudness(loud, specific))
        rough.append(sq.roughness_ecma(window.copy(), RATE)[0])
    c = 100 * np.median(concentration(x))
    print(
        f"{binary.name} {scene} {level:.2f} LUFS, strongest 5 Hz {c:.2f}%, "
        f"sharpness {np.mean(sharp):.3f}, roughness {np.mean(rough):.3f} {np.round(rough, 3)}"
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binaries", type=Path, nargs="+")
    parser.add_argument("--cruise", action="store_true")
    args = parser.parse_args()
    for name in args.binaries:
        lateral(name)
        if args.cruise:
            for scene in ("cockpit", "fin"):
                cruise(name, scene)
