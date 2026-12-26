"""Numerical controls for local colour errors. No output image or game lookup."""
import argparse
import csv
from pathlib import Path

import numpy as np
from scipy import ndimage

from audit import Frame, MARGIN, distance, linear, patch_list, tiles, transform, Y
from metrics import srgb


def sensitivity(f, ix, mask, step):
    """Shift the measurement coordinates over the survey's registration scale."""
    d = MARGIN[f.view]
    h, w = mask.shape
    y, x = ix
    margins = np.s_[max(d-y.start, 0):min(h, f.photo.shape[0]-d-y.start),
                    max(d-x.start, 0):min(w, f.photo.shape[1]-d-x.start)]
    keep = np.zeros_like(mask)
    keep[margins] = True
    visible = ndimage.minimum_filter(f.visible.astype(np.uint8),
                                    size=2*d+1, mode="constant")[ix]
    valid = keep & mask & visible.astype(bool)
    # Only use the intersection of valid support for all offsets.
    yy, xx = np.indices(mask.shape)
    lower = [np.clip(yy + y.start + dy, 0, f.photo.shape[0]-1) for dy in (-d, 0, d)]
    right = [np.clip(xx + x.start + dx, 0, f.photo.shape[1]-1) for dx in (-d, 0, d)]
    observed, = tiles([linear(f.auto[ix]/255.)], valid, step)
    if not len(observed):
        return np.nan, np.nan
    differences = []
    for row in lower:
        for col in right:
            reference, = tiles([linear(f.photo[row, col]/255.)], valid, step)
            differences.append(distance(reference, observed)["de"])
    return min(differences), max(differences)


def evaluate(f):
    sun = f.meta["sun"][2]
    white = np.pi*f.meta["ambient"][:3] + max(0, sun)*f.meta["direct"][:3]
    white /= white @ Y
    for ident, name, kind, ix in patch_list(f.view):
        step = 8 if isinstance(ident, str) else 16
        valid = f.valid(kind)[ix]
        # At camera-visible ground points this isolates the effect of
        # removing every last photon scattered toward the eye in the air.
        # Sky and cloud pixels have no equivalent black-ground endpoint.
        mask = valid & f.simple[ix] if kind else valid
        if mask.sum() < 64:
            continue
        target = linear(f.photo[ix]/255.)
        x = f.hdr[ix].astype(float) * f.steady
        cases = {
            "steady": linear(f.auto[ix]/255.),
            "neutral": transform(x / white, "top80"),
            "secant": transform(x, "top0"),
            "ratio": transform(x, "top100"),
        }
        if kind:
            no_air = f.trans[ix].astype(float)*f.surface[ix]*f.steady
            cases["no_path"] = transform(no_air, "top80")
        noise = sensitivity(f, ix, valid, step)
        ref, *alternatives = tiles([target, *cases.values()], mask, step)
        if not len(ref):
            continue
        row = dict(base=Path(f.base).name, area=ident, support=mask.sum(),
                   shift_min=noise[0], shift_max=noise[1])
        for mode, value in zip(cases, alternatives):
            score = distance(ref, value)
            for key in ("de", "dL", "da", "db", "chrom"):
                row[mode+"_"+key] = score[key]
        yield row


def path_controls(f, path):
    """The same black-receiver centres as the separate haze solver."""
    first, secondary = {}, {}
    for line in (path/"local-v2.log").read_text().splitlines():
        bits = line.split()
        if bits and bits[0] in ("crowns", "field", "pasture"):
            first[bits[0]] = np.array(bits[-3:], float)/1000.
    key = None
    for line in (path/"mc-v2.log").read_text().splitlines():
        if "angular terrain" in line:
            key = line.split()[0]
        if "secondary" in line:
            secondary[key] = np.array(line.split()[-3:], float)/1000.
    centres = {"crowns": (446, 446), "field": (350, 697), "pasture": (313, 631)}
    print("At the independent atmospheric probes, 9 × 9 windows, gain", f.steady)
    print("site   HDR, model scatter, MC scatter, photo equivalent, game code, "
          "MC code, photo code")
    for key, (x, y) in centres.items():
        ix = np.s_[y-4:y+5, x-4:x+5]
        use = f.valid(1)[ix] & f.simple[ix] & np.isfinite(f.target[ix]).all(-1)
        if use.sum() < 40:
            print(f"{key:8} {use.sum()} rays under terrain replay, insufficient support")
            continue
        raw = f.hdr[ix][use].astype(float)
        air = f.air[ix][use]
        mc = first[key] + secondary[key]
        target = (f.target[ix][use] / f.steady).mean(axis=0)
        # Compare average codes, with the same camera. The independent path
        # estimate is local to the aperture. No image is rendered from it.
        corrected = srgb(transform((raw - air + mc)*f.steady, "top80")) * 255
        show = lambda rgb: "/".join(f"{n:.2f}" for n in rgb)
        def mean(img):
            return show(img[ix][use].mean(axis=0))
        print(f"{key:8}", *(show(a * 1000.) for a in (raw.mean(0), air.mean(0), mc, target)),
              mean(f.auto), show(corrected.mean(0)), mean(f.photo))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("bases", nargs="+")
    p.add_argument("--haze", type=Path, help="Local logs from the separate sky/haze experiment")
    p.add_argument("--csv", help="Save controls here")
    args = p.parse_args()
    output = []
    for base in args.bases:
        is_olden = Path(base).name.split("-")[0] == "olden"
        frame = Frame(base, inverse=is_olden and args.haze is not None)
        if args.haze is not None and is_olden:
            path_controls(frame, args.haze)
        print(base, "AE, white, secant, ratios, no path, shift min/max")
        keys = ["steady_de", "neutral_de", "secant_de", "ratio_de", "no_path_de",
                "shift_min", "shift_max"]
        for record in evaluate(frame):
            output.append(record)
            print(f"{str(record['area']):>3} ", *(f"{record.get(k,np.nan):5.2f}" for k in keys))
    if args.csv:
        with open(args.csv, "w", newline="") as stream:
            out = csv.DictWriter(stream, fieldnames=sorted({k for r in output for k in r}))
            out.writeheader()
            out.writerows(output)
