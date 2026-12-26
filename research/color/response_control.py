"""Predict camera-only changes on the same captured HDR input at steady state."""
import argparse
import csv
from pathlib import Path

import numpy as np

from audit import Frame, distance, linear, patch_list, srgb, tiles, transform

LUMA = np.array([.2126, .7152, .0722])
GREY = .18 / .82
CARD = np.pi * 12.5 / 250


def histogram(frame, selection=None):
    """Replicate the 2048-point exposure meter on the unjittered FP16 scene."""
    sun, direct, ambient = [frame.meta[key][:3] for key in ("sun", "direct", "ambient")]
    reference = 20 / ((ambient*np.pi + max(0, sun[2])*direct) @ LUMA)
    height, width = frame.hdr.shape[:2]
    j = np.arange(2048)
    x, y = j % 64, j // 64
    u = ((x*32 + (29*y % 32) + .5)*width / 2048).astype(int)
    v = ((y*64 + (23*x % 64) + .5)*height / 2048).astype(int)
    if selection is not None:
        mask = selection[v, u]
        u, v = u[mask], v[mask]
    light = frame.hdr[v, u] @ LUMA.astype(np.float32)
    index = np.clip(44. + 4.*np.log2(np.maximum(.0001, light * np.float32(reference))), 0, 63)
    left = index.astype(int)
    t = np.floor((index-left)*1024+.5)
    counts = (np.bincount(left, weights=1024-t, minlength=64) +
              np.bincount(np.minimum(63, left+1), weights=t, minlength=64))
    assert counts.sum() == len(u)*1024
    return counts, reference


def correction(counts):
    """Trimmed histogram integrals and the optics lab's Huber estimate."""
    end = np.cumsum(counts)/counts.sum()
    def value(lo, hi):
        weights = np.diff(np.clip(np.r_[0., end], lo, hi))
        return (weights @ (.25*np.arange(64) - 11.)) / (hi-lo)
    dark, middle, bright = value(.005, .04), value(.10, .90), value(.96, .995)
    white = bright - np.log2(.9 / CARD)
    low, center, high = sorted([0., middle, white])
    shift = np.clip((middle + white)/3, min(center, .5*(center+high-1)),
                    max(center, .5*(center+low+1)))
    shift = np.clip(shift, min(0., middle), max(0., middle))
    shift = np.clip(max(shift, bright - np.log2(.8/(12.5 / 120))), -3., 2.)
    pivot = .5*np.log2(.90/CARD)
    def amount(value, reflectance):
        return (np.log2(reflectance / CARD) - value) / max(.01, pivot-value)
    strength = max(amount(dark-shift, .02), amount(middle-shift, .10))
    span = np.clip((bright-dark-np.log2(9))/np.log2(5), 0., 1.)
    k = np.clip(strength, 0., 2./3.) * span**2 * (3.-2.*span)
    return shift, k, dark, middle, bright


def adaptive(x, strength):
    """Scale radiance before the R80 transfer. Preserve incident RGB ratios."""
    y = np.maximum(0., x @ LUMA)
    ratio = (1 + GREY**2 * (.9/CARD) / (y*y + (GREY/512)**2)) ** (.5*strength)
    return transform(x*ratio[..., None], "top80")


def controls(f):
    counts, reference = histogram(f)
    shift, k, dark, middle, bright = correction(counts)
    gain = GREY*reference*2**(-shift)
    print(f"{Path(f.base).name}  actual gain {f.steady:.4f}  prediction {gain:.4f}  "
          f"k {k:.5f}  dark {dark:.3f}  middle {middle:.3f}  bright {bright:.3f}")
    # Restrict the comparison to daylight states within meter and shutter bounds.
    if abs(np.log2(f.steady/gain)) > .01:
        raise ValueError("Meter gain mismatch. Verify shader version and shutter limits.")
    if f.compression is not None:
        if abs(k-f.compression) > .0001:
            raise ValueError("Histogram differs from the native adaptive endpoint")
        subset = np.s_[::4, ::4]
        predicted = adaptive(f.hdr[subset].astype(float)*f.steady, f.compression)
        diff = abs(255.*srgb(predicted)-f.adaptive[subset])
        p99 = np.percentile(diff, 99)
        print(f"Native endpoint k {f.compression:.6f}  p99 {p99:.3f} code  maximum {diff.max():.3f}")
        if p99 > 1.05:
            raise ValueError("Native endpoint response differs from the prediction")
    print("area    AE    adaptive    AE dL*   adaptive dL*    AE chroma   adaptive chroma   global")
    for ident, name, kind, ix in patch_list(f.view):
        mask = f.display(kind)[ix]
        if mask.sum() < 64:
            continue
        x = f.hdr[ix].astype(float) * f.steady
        cases = {
            "steady": linear(f.auto[ix]/255.),
            "adaptive": adaptive(x, k),
            # Reinhard et al. equation 3 at the same camera gain. Preserve
            # chromaticity until the sRGB cube is reached.
            "global": np.clip(x/(1.+(x @ LUMA)[..., None]), 0., 1.),
        }
        ref, *predictions = tiles([linear(f.photo[ix]/255.), *cases.values()], mask,
                                  8 if isinstance(ident, str) else 16)
        if not len(ref):
            continue
        row = dict(base=Path(f.base).name, area=ident, gain=f.steady,
                   predicted=gain, compression=k, dark=dark, middle=middle, bright=bright)
        for tag, values in zip(cases, predictions):
            for key, value in distance(ref, values).items():
                row[tag+"_"+key] = value
        print(f"{str(ident):>3}  {row['steady_de']:6.1f} {row['adaptive_de']:8.1f} "
              f"{row['steady_dL']:11.1f} {row['adaptive_dL']:11.1f} "
              f"{row['steady_chrom']:12.1f} {row['adaptive_chrom']:15.1f} {row['global_de']:10.1f}")
        yield row


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("base", nargs="+")
    p.add_argument("--csv", help="Write numerical results")
    args = p.parse_args()
    output = [row for base in args.base for row in controls(Frame(base, inverse=False))]
    if args.csv:
        with open(args.csv, "w", newline="") as stream:
            out = csv.DictWriter(stream, fieldnames=output[0].keys())
            out.writeheader()
            out.writerows(output)
