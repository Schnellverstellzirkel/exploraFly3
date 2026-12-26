#!/usr/bin/env python3
"""Aggregate independent spectral-band MC runs. No image inputs."""
import csv
import math
import sys
from pathlib import Path


def summarize(path):
    weights = (.2126, .7152, .0722)
    with path.open() as stream:
        samples = sorted(csv.DictReader(stream), key=lambda x: (x["case"],x["type"],x["band"]))
    if not samples or len(samples) % 3:
        raise ValueError(f"{path} has incomplete bands")
    print(f"{path.name} · values ×1000, per unit incident normal beam")
    print("   trial       model Y   MC Y    std err   ΔEV   model RGB         MC RGB")
    for start in range(0, len(samples), 3):
        triple = samples[start:start + 3]
        if [x["band"] for x in triple] != ["0", "1", "2"]:
            raise ValueError(f"Unpaired spectral bands at {start}")
        tag = triple[0]
        if any((row["case"], row["type"]) != (tag["case"], tag["type"]) for row in triple):
            raise ValueError(f"Mixed trials at {start}")

        def bands(key):
            return [float(r[key]) for r in triple]

        model, ref, stderr = (bands(key) for key in ("approx", "ref", "stderr"))
        model_y = sum(w * v for w, v in zip(weights, model))
        ref_y = sum(w * v for w, v in zip(weights, ref))
        err = math.sqrt(sum((w * s) ** 2 for w, s in zip(weights, stderr)))
        ev = math.log2(ref_y / model_y)
        fmt = lambda values: " ".join(f"{v:6.2f}" for v in values)
        print(f'{tag["type"]} {tag["case"]:10} {model_y:7.3f} {ref_y:7.3f} {err:7.4f}'
              f' {ev:+6.3f} {fmt(model)} {fmt(ref)}')
    if samples[0]["type"] == "L":
        print(f'Peak absolute z for single scattering {max(abs(float(x["zSingle"])) for x in samples):.3f}')


for file in sys.argv[1:]:
    summarize(Path(file))
