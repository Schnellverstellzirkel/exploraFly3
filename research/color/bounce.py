"""Bounds on the effect of replacing terrain's diffuse incident-light model.

Use the renderer decomposition at the time of the study. Only in-gamut
photo pixels are used for camera-equivalent luminance diagnostics. No
coefficient measured here is used in the renderer.
"""

import argparse
import csv
from pathlib import Path

import numpy as np

from audit import Frame, Y, patch_list, transform
from metrics import lab, linear, delta00


def bounds(f):
    sun = f.meta["direct"][:3]/np.pi
    sine = max(0., f.meta["sun"][2])
    for ident, name, kind, ix in patch_list(f.view):
        if kind != 1:
            continue
        mask = f.valid(1)[ix] & f.simple[ix] & np.isfinite(f.target[ix]).all(-1)
        samples = f.trace[ix][mask].astype(float)
        if len(samples) < 64:
            continue
        sky_factor = samples[:, 5, 3:4]
        diffuse = samples[:, 5, :3]
        # Recover cloudAmbient from the exact terms of landscape.glsl.
        sky = diffuse / ([.155, .14, .12] + sky_factor*[.66, .83, 1.08])
        direct = samples[:, 4, :3]
        rho = (samples[:, 1, :3] - direct) / np.maximum(diffuse, 1.e-12)
        air = samples[:, 2, :3]
        trans = samples[:, 3, :3]
        exposed = f.target[ix][mask] / f.steady
        photo = linear(f.photo[ix][mask] / 255.)
        light = (direct @ Y) / np.maximum(samples[:, 1, :3] @ Y, 1.e-10)
        underlying = (samples[:, 7, 0] < .1) & (light < .1)
        # Within the isotropic-sky approximation, the strongest possible
        # single diffuse bounce sees the full sky and is white, unshadowed
        # and perpendicular to the beam on every surrounding face.
        black = sky * sky_factor
        peak = black + (1.-sky_factor)*(sky + sun)
        local = black + (1.-sky_factor)*rho*(sky + sun*sine*samples[:, 4, 3:4])
        for group, use in (("all", np.ones(len(light), bool)), ("shade", underlying)):
            if use.sum() < 64:
                continue
            def luminance(rgb):
                return np.mean(rgb[use] @ Y)
            prediction = lambda field: air + trans*(direct + rho*field)
            def compare(rgb):
                ls = lab(transform(rgb[use]*f.steady, "top80").mean(0))
                return delta00(lab(photo[use].mean(0)), ls)
            target = luminance(exposed)
            row = dict(base=Path(f.base).name, area=ident, name=name, group=group, n=use.sum(),
                       fraction=use.mean(), sky_fraction=sky_factor[use].mean(),
                       effective_rho=luminance(rho), rho_p90=np.percentile(rho[use]@Y, 90),
                       source_y=target, actual_y=luminance(samples[:, 0, :3]))
            for model, field in (("original", diffuse), ("black", black),
                                 ("self", local), ("limit", peak)):
                rgb = prediction(field)
                row[model+"_y"] = luminance(rgb)
                row[model+"_de"] = compare(rgb)
            row["over_peak_ev"] = np.log2(target / row["limit_y"])
            row["physical_gap_ev"] = np.log2(target / row["original_y"])
            yield row


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("bases", nargs="+")
    p.add_argument("--csv", help="Save numerical report")
    args = p.parse_args()
    output = []
    for case in args.bases:
        print(case, "n, area%, sky factor, diffuse rho, emitted/eq Y x1000, residual EV now/peak, "
              "ΔE(mean) now/black/self/peak")
        for r in bounds(Frame(case)):
            output.append(r)
            if r["group"] == "all" and r["area"] not in (0,1,3,6,14,16,20):
                continue
            print(f"{r['group']:>5} {str(r['area']):>2} {r['n']:5d} {100*r['fraction']:5.1f}% "
                  f"{r['sky_fraction']:.2f} {r['effective_rho']:.3f} "
                  f"{r['actual_y']*1e3:5.1f}/{r['source_y']*1e3:5.1f} "
                  f"{r['physical_gap_ev']:+.2f}/{r['over_peak_ev']:+.2f} ",
                  *(f"{r[k+'_de']:5.1f}" for k in ("original", "black", "self", "limit")))
    if args.csv:
        with open(args.csv, "w", newline="") as stream:
            out = csv.DictWriter(stream, fieldnames=output[0].keys())
            out.writeheader()
            out.writerows(output)
