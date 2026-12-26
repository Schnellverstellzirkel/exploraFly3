"""Measure field-of-view and meter effects on rays clear of both aircraft."""
import argparse

import numpy as np
from scipy import ndimage

from audit import Frame, MARGIN, distance, glider_panel, linear, patch_list, tiles
from response_control import GREY, adaptive, correction, histogram


def compare(open_view, pilot):
    if (open_view.hdr.shape != pilot.hdr.shape or open_view.view != pilot.view or
            not all(np.array_equal(open_view.meta[key], pilot.meta[key])
                    for key in ("sun", "cloud", "ambient", "direct"))):
        raise ValueError("Compare the same lighting, camera and extent")
    airframe = pilot.trace[..., 0, 3] < 0
    if not airframe.any() or (open_view.trace[..., 0, 3] < 0).any():
        raise ValueError("Expect the same view first empty and then occupied")
    common = ~ndimage.maximum_filter(airframe, 2*MARGIN[pilot.view]+1)
    print(f"Opaque aircraft {100*airframe.mean():.1f}% of the frame, "
          f"gain {open_view.steady:.4f} to {pilot.steady:.4f}, "
          f"compression {open_view.compression:.5f} to {pilot.compression:.5f}")
    if open_view.view != "tafjord":
        raise ValueError("The canopy outline was surveyed on the Tafjord view")
    # A sensitivity control for the smaller glider panel. Count the rays
    # occluded in both views using only the actual rendered light readings.
    # No photographed RGB or combined image is used by this meter.
    panel = glider_panel(airframe.shape)
    shared = airframe & panel
    ground, reference = histogram(open_view, ~shared)
    instruments, _ = histogram(pilot, shared)
    assert (ground+instruments).sum() == 2048*1024
    shift, strength, *_ = correction(ground+instruments)
    gain = GREY*reference*2**(-shift)
    print(f"Panel outline {100*panel.mean():.1f}%, shared {100*shared.mean():.1f}%, "
          f"gain {gain:.4f} compression {strength:.5f}")
    print("area tiles   empty       gain only       gain+tone     occupied     shared meter")
    print("              ΔE / ΔL*      ΔE / ΔL*      ΔE / ΔL*      ΔE / ΔL*      ΔE / ΔL*")
    for ident, name, kind, ix in patch_list(pilot.view):
        mask = open_view.display(kind)[ix] & common[ix]
        hdr = open_view.hdr[ix].astype(float)
        # Re-evaluate the empty HDR with the meter readings from the cockpit.
        # The final native endpoint also includes glass and aircraft effects.
        cases = [linear(open_view.adaptive[ix]/255.),
                 adaptive(hdr * pilot.steady, open_view.compression),
                 adaptive(hdr * pilot.steady, pilot.compression),
                 linear(pilot.adaptive[ix]/255.),
                 adaptive(hdr * gain, strength)]
        ref, *estimates = tiles([linear(open_view.photo[ix]/255.), *cases], mask,
                                8 if isinstance(ident, str) else 16)
        if not len(ref):
            print(ident, "occluded")
            continue
        scores = [distance(ref, x) for x in estimates]
        print(f"{str(ident):>3} {len(ref):5}", *(f"{s['de']:6.1f}/{s['dL']:+6.1f}" for s in scores))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("open_view")
    p.add_argument("pilot")
    args = p.parse_args()
    compare(Frame(args.open_view, inverse=False), Frame(args.pilot, inverse=False))
