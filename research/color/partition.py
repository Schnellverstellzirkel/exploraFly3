"""Surface and lighting controls, independent of photo pixel values.

Classify only by the GPU's snow, stand and lighting outputs. The matched
photograph provides observed display values after membership is fixed.
"""
import argparse
import csv
from pathlib import Path

import numpy as np

from audit import Frame, Y, linear, patch_list, transform
from metrics import delta00, lab


def classify(samples):
    snow, stand, ground, _ = samples[:, 7].T
    beam = samples[:, 4, 3]
    yield "all", np.ones(len(snow), dtype=bool)
    yield "canopy", stand > .9
    yield "snow", snow > .9
    yield "mixed", (snow > .1) & (snow <= .9)
    bare = (snow <= .1) & (stand <= .1)
    yield "open", bare
    yield "direct", bare & (beam > .8) & (ground > .8)
    yield "overcast", bare & (beam < .05)
    yield "shadow", bare & (beam > .8) & (ground < .05)


def cohorts(frame):
    for ident, name, kind, ix in patch_list(frame.view):
        if kind != 1:
            continue
        selected = frame.valid(1)[ix] & frame.simple[ix]
        entries = frame.trace[ix][selected].astype(float)
        photo = linear(frame.photo[ix][selected] / 255.)
        for label, valid in classify(entries):
            if valid.sum() < 128:
                continue
            data = entries[valid]
            surface, path, through, beam, sky = [data[:, i, :3] for i in range(1, 6)]
            diffuse = surface - beam
            incident = data[:, 6, :3] @ frame.meta["sun"][:3]
            display = transform(data[:, 0, :3] * frame.steady, "top80")
            shade = transform((path + through*diffuse)*frame.steady, "top80")
            reference = lab(photo[valid].mean(0))
            actual = lab(display.mean(0))
            lower = lab(shade.mean(0))
            def mean(rgb):
                return np.mean(rgb @ Y)
            yield dict(base=Path(frame.base).name, area=ident, cohort=label, n=valid.sum(),
                       fraction=valid.mean(), sun_cos=incident.mean(),
                       sky_view=data[:, 5, 3].mean(), snow=data[:, 7, 0].mean(),
                       stand=data[:, 7, 1].mean(), cloud_t=data[:, 4, 3].mean(),
                       ground_t=data[:, 7, 2].mean(), range_m=data[:, 1, 3].mean(),
                       beam_share=mean(through*beam)/mean(data[:, 0, :3]),
                       air_share=mean(path)/mean(data[:, 0, :3]),
                       rho=mean(diffuse / np.maximum(sky, 1.e-9)),
                       incident_sky=mean(sky), beam=mean(beam), diffuse=mean(diffuse),
                       target_L=reference[0], L=actual[0], diffuse_L=lower[0],
                       dL=actual[0]-reference[0], da=actual[1]-reference[1],
                       db=actual[2]-reference[2], de=delta00(reference, actual),
                       shade_de=delta00(reference, lower))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("base", nargs="+")
    p.add_argument("--csv", help="Write numerical results")
    args = p.parse_args()
    output = []
    for path in args.base:
        print(path, "cohort   support%  rho  sky  directY%   airY%   L* source/actual/no sun   Δb*")
        for r in cohorts(Frame(path, inverse=False)):
            output.append(r)
            labels = ("all", "open", "snow", "canopy")
            if r["cohort"] in labels and r["fraction"] >= .03:
                print(f"{str(r['area']):>3} {r['cohort']:8} {100*r['fraction']:6.1f} "
                      f"{r['rho']:6.3f} {r['sky_view']:5.2f} {100*r['beam_share']:6.1f} "
                      f"{100*r['air_share']:6.1f} {r['target_L']:9.1f} {r['L']:6.1f} "
                      f"{r['diffuse_L']:6.1f} {r['db']:8.1f}")
    if args.csv:
        with open(args.csv, "w", newline="") as stream:
            out = csv.DictWriter(stream, fieldnames=output[0].keys())
            out.writeheader()
            out.writerows(output)
