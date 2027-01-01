"""Report black-receiver light in a finite range and check throughput."""
import argparse
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from score import samples

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "optics"))
from chroma import srgb, transform


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="forward haze probe .bin")
    parser.add_argument("--control", type=Path, help="same rays before the change")
    parser.add_argument("--km", type=float, nargs=2, default=(0., 64.), metavar=("MIN", "MAX"))
    parser.add_argument("--gain", type=float, default=12.)
    parser.add_argument("--photo", type=Path, help="optional native-resolution registered photograph")
    parser.add_argument("--origin", type=int, nargs=2, default=(0, 0), metavar=("X", "Y"))
    args = parser.parse_args()
    rays, grid = samples(args.path)
    lo, hi = args.km
    if grid[-1] or not 0 <= lo < hi or not args.gain > 0:
        parser.error("Expected forward probes, an increasing range and a positive gain")
    selected = ((rays["material"] == 1) & (rays["path"][:, 0] > lo) &
                (rays["path"][:, 0] < hi))
    if not selected.any():
        parser.error("No terrain in this range")
    print(f"{selected.sum()} terrain rays between {lo} and {hi} km")
    if args.photo:
        x, y = args.origin
        w, h = grid[:2]
        with Image.open(args.photo) as photo:
            if x < 0 or y < 0 or x+w > photo.width or y+h > photo.height:
                parser.error("Registered view must be inside the photo")
            crop = np.asarray(photo.crop((x, y, x+w, y+h)).convert("RGB"))
        rgb = crop[rays["y"][selected], rays["x"][selected]]
        codes = rgb @ [.213, .715, .072]
        print("Photo Y′ p2 p10 p50 p90", np.percentile(codes, [2, 10, 50, 90]).round(2))
        low = codes <= np.percentile(codes, 10)
        print("Photo bottom decile median RGB", np.median(rgb[low], axis=0))

    def show(label, data):
        light = data["air"][selected]
        print(label, "median linear RGB × 1000", np.median(light * 1000, axis=0).round(5))
        for ev in (-.5, 0., .5):
            rgb = 255 * srgb(transform(light * args.gain * 2**ev, "top80"))
            y = rgb @ [.213, .715, .072]
            print(f"  {ev:+.1f} EV  median RGB", np.median(rgb, axis=0).round(2),
                  "Y′ p5 p50 p95", np.percentile(y, [5, 50, 95]).round(2))

    if args.control:
        other, original = samples(args.control)
        if original != grid or any(not np.array_equal(other[k], rays[k])
                                   for k in ("x", "y", "path", "material")):
            parser.error("Control and probe must have matching rays")
        error = np.abs(other["trans"] - rays["trans"]).max()
        print("Maximum absolute throughput difference across all paths", error)
        show("Control", other)
    show("Probe", rays)


if __name__ == "__main__":
    main()
