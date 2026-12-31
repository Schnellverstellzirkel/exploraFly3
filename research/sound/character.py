"""Compare unprocessed 48 kHz sound engine output at several timescales."""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import pyloudnorm as pyln
from scipy import signal
from scipy.io import wavfile

RATE = 48000
METER = pyln.Meter(RATE)


def render(binary, condition, *args):
    if condition == "pcm":
        raw = binary.read_bytes()
        if len(raw) < 2 * RATE * 8 or len(raw) % 8:
            raise ValueError(f"{binary} needs at least two seconds of stereo f32le at 48 kHz")
    else:
        raw = subprocess.check_output([binary.resolve(), condition, *args])
    x = np.frombuffer(raw, dtype="<f4").astype(float).reshape(-1, 2)
    if not np.isfinite(x).all():
        raise ValueError(f"{condition} has nonfinite output")
    return x


def concentration(x, rate=RATE):
    """Fraction of power in the strongest contiguous five Hertz, once per second."""
    one_channel = x if x.ndim == 1 else x[:, 0]
    rows = one_channel[: len(one_channel) // rate * rate].reshape(-1, rate)
    bins = np.abs(np.fft.rfft(rows * np.hanning(rate), axis=1)) ** 2
    selected = bins[:, 39:1200]
    powers = np.lib.stride_tricks.sliding_window_view(selected, 5, axis=1).sum(axis=-1)
    return powers.max(axis=1) / np.maximum(1.0e-30, selected.sum(axis=1))


def components(x):
    """Individual physical orders. Two rotations of the governor are not assumed equal."""
    left = x[:, 0]
    n = len(x)
    w = np.hanning(n)
    spectrum = abs(np.fft.rfft(left * w)) ** 2 * 2.0 / (n * (w @ w))
    f = np.fft.rfftfreq(n, 1.0 / RATE)

    def db(power):
        return 10.0 * np.log10(1.0e-24 + power)

    tones = [db(spectrum[abs(f - k) < 0.83].sum()) for k in (40.625, 80, 130, 160, 240, 320, 480)]
    top = db(spectrum[(f >= 3200) & (f < 13000)].sum())
    return tones, top


def stats(binary, condition):
    raw = render(binary, condition)
    x = raw[RATE:]
    peak = 20.0 * np.log10(max(1.0e-12, np.max(abs(signal.resample_poly(raw, 4, 1, axis=0)))))
    loud = METER.integrated_loudness(x)
    focus = 100 * np.median(concentration(x))
    coherence = np.corrcoef(x.T)[0, 1]
    label = str(binary) if condition == "pcm" else binary.name
    row = f"{label:12} {condition:8} {loud:6.2f} {peak:6.2f} {focus:6.2f}% {coherence:6.3f}"
    if condition in ("cockpit", "fin", "cut"):
        tones, top = components(x)
        row += "  " + " ".join(f"{n:5.1f}" for n in [*tones, top])
    if condition == "pull":
        quiet, loud, closed = (
            METER.integrated_loudness(raw[i * RATE : (i + 1) * RATE]) for i in [1, 4, 8]
        )
        row += f"   increase {loud - quiet:+.1f} LU, return {closed - quiet:+.1f} LU"
    if condition == "pcm":
        hz, psd = signal.welch(x, RATE, nperseg=RATE, noverlap=0, axis=0)
        upper = psd[(hz >= 5000) & (hz < 20000)].sum(axis=0).mean()
        row += f"   5–20 kHz {10 * np.log10(upper + 1.e-24):.1f} dBFS"
    print(row, flush=True)


def comparison(binaries, condition, name):
    """One linear gain for every take, matched by integrated programme loudness."""
    takes = [render(binary, condition) for binary in binaries]
    levels = np.array([METER.integrated_loudness(x) for x in takes])
    if not np.all(np.isfinite(levels)):
        raise ValueError("Cannot match a silent clip")
    peaks = np.array([np.max(abs(x)) for x in takes])
    level = min(-24.0, np.min(levels + 20.0 * np.log10(0.85 / peaks)))
    gap = np.zeros((RATE // 2, 2))
    seq = []
    for i, (x, original) in enumerate(zip(takes, levels, strict=True)):
        if i:
            seq.append(gap)
        g = 10.0 ** ((level - original) / 20.0)
        # Only the last 10 ms are faded before the silent interval.
        x[-480:] *= np.linspace(1.0, 0.0, 480)[:, None]
        seq.append(x * g)
    wavfile.write(name, RATE, np.rint(32767 * np.concatenate(seq)).astype("<i2"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binaries", type=Path, nargs="+")
    parser.add_argument("--ab", type=Path)
    parser.add_argument("--scene", default="pull")
    parser.add_argument(
        "--pcm", action="store_true", help="compare decoded 48 kHz stereo float files"
    )
    args = parser.parse_args()
    columns = "binary       scene      LUFS   dBTP    focus    L/R"
    print(columns if args.pcm else columns + "    41    80   130   160   240   320   480   3k+")
    scenes = ("pcm",) if args.pcm else ("cockpit", "fin", "cut", "pull", "orbit", "flight", "speed")
    for mode in scenes:
        for binary in args.binaries:
            stats(binary, mode)
    if args.ab:
        comparison(args.binaries, "pcm" if args.pcm else args.scene, args.ab)
